#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <format>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "lob/order_book.hpp"
#include "workloads.hpp"

namespace bench {
namespace {

using Clock = std::chrono::steady_clock;  // never jumps, unlike a wall clock

constexpr int kCommands = 500'000;  // timed in each run

double nanoseconds(Clock::duration time) {
    return std::chrono::duration<double, std::nano>(time).count();
}

// ---- Running one workload ----

// What the book reported. Counting is the only work done for each event.
struct Counts {
    std::int64_t accepted = 0;
    std::int64_t cancelled = 0;
    std::int64_t trades = 0;
    lob::Quantity traded = 0;
    std::int64_t refused = 0;
};

void count(const lob::Event& event, Counts& counts) {
    if (const auto* trade = std::get_if<lob::Trade>(&event)) {
        ++counts.trades;
        counts.traded += trade->quantity;
    } else if (std::holds_alternative<lob::Accepted>(event)) {
        ++counts.accepted;
    } else if (std::holds_alternative<lob::Cancelled>(event)) {
        ++counts.cancelled;
    } else {
        ++counts.refused;
    }
}

void send(const Command& command, lob::OrderBook& book) {
    switch (command.action) {
        case Action::Limit:
            book.add_limit(command.order);
            break;
        case Action::Ioc:
            book.add_ioc(command.order);
            break;
        case Action::Cancel:
            book.cancel(command.order.id);
            break;
    }
}

// A fast result means nothing if the book skipped the work.
void check(const Counts& counts, const Workload& workload) {
    const Expected& expected = workload.expected;
    if (counts.accepted != expected.accepted ||
        counts.cancelled != expected.cancelled ||
        counts.traded != expected.traded || counts.refused != 0) {
        throw std::runtime_error(std::format(
            "{}: the book did not do the expected work", workload.name));
    }
}

// Times all the commands together. The clock is read only twice, so it adds
// almost nothing to the result.
double time_together(const Workload& workload, Counts& counts) {
    counts = {};
    lob::OrderBook book([&counts](const lob::Event& e) { count(e, counts); });
    for (const Command& command : workload.setup) send(command, book);

    const auto start = Clock::now();
    for (const Command& command : workload.commands) send(command, book);
    const auto stop = Clock::now();

    check(counts, workload);
    return nanoseconds(stop - start);
}

// Times every command by itself. Each time also includes about one clock
// reading, and can be wrong by up to one step of the clock.
void time_each(const Workload& workload, std::vector<double>& times) {
    Counts counts;
    lob::OrderBook book([&counts](const lob::Event& e) { count(e, counts); });
    for (const Command& command : workload.setup) send(command, book);

    times.resize(workload.commands.size());
    for (std::size_t i = 0; i < times.size(); ++i) {
        const auto start = Clock::now();
        send(workload.commands[i], book);
        const auto stop = Clock::now();
        times[i] = nanoseconds(stop - start);
    }

    check(counts, workload);
}

// ---- Summing up many runs ----

// The smallest value that at least this percentage of the values don't exceed.
double percentile(const std::vector<double>& sorted, double percent) {
    const auto size = static_cast<double>(sorted.size());
    const auto rank = static_cast<std::size_t>(std::ceil(size * percent / 100));
    return sorted[std::max<std::size_t>(rank, 1) - 1];
}

double median(std::vector<double> values) {
    std::sort(values.begin(), values.end());
    return percentile(values, 50);
}

struct Result {
    std::string_view name;
    std::int64_t trades;
    std::vector<double> totals;  // one value per run in each of these
    std::vector<double> p50;
    std::vector<double> p99;
    std::vector<double> p99_9;
    std::vector<double> slowest;
};

Result measure(const Workload& workload, int runs) {
    Counts counts;
    std::vector<double> times;
    // Practice runs, not recorded, to warm up the caches and the processor.
    time_together(workload, counts);
    time_each(workload, times);

    Result result{workload.name, counts.trades, {}, {}, {}, {}, {}};
    for (int run = 0; run < runs; ++run) {
        result.totals.push_back(time_together(workload, counts));

        time_each(workload, times);
        std::sort(times.begin(), times.end());
        result.p50.push_back(percentile(times, 50));
        result.p99.push_back(percentile(times, 99));
        result.p99_9.push_back(percentile(times, 99.9));
        result.slowest.push_back(times.back());
    }
    return result;
}

// ---- Printing ----

void print_setup(int commands, int runs) {
    // The smallest step the clock can show, and what one reading costs.
    constexpr int kReadings = 1'000'000;
    double step = 1e9;
    const auto start = Clock::now();
    auto previous = start;
    for (int i = 0; i < kReadings; ++i) {
        const auto now = Clock::now();
        if (now != previous) step = std::min(step, nanoseconds(now - previous));
        previous = now;
    }
    const double cost = nanoseconds(previous - start) / kReadings;

    std::cout << std::format("Compiler version: {}\nFlags: {}\n", __VERSION__,
                             BENCH_FLAGS)
              << std::format("Clock: smallest step seen {:.0f} ns, ", step)
              << std::format("one reading takes about {:.0f} ns\n", cost)
              << std::format("Each run: {} commands, repeated {} times\n",
                             commands, runs);
#ifndef NDEBUG
    std::cout << "WARNING: this is a debug build. Ignore its speeds.\n";
#endif
}

void print_results(const std::vector<Result>& results, int commands) {
    const auto millions_per_second = [commands](double total) {
        return commands / total * 1000;
    };

    std::cout << "\nSpeed, in million commands per second\n"
              << std::format("{:<16}{:>9}{:>9}{:>9}{:>12}{:>10}\n", "workload",
                             "median", "slowest", "fastest", "ns/command",
                             "trades");
    for (const Result& result : results) {
        const double middle = median(result.totals);
        const auto [fastest, slowest] =
            std::minmax_element(result.totals.begin(), result.totals.end());
        std::cout << std::format(
            "{:<16}{:>9.2f}{:>9.2f}{:>9.2f}{:>12.1f}{:>10}\n", result.name,
            millions_per_second(middle), millions_per_second(*slowest),
            millions_per_second(*fastest), middle / commands, result.trades);
    }

    std::cout << "\nTime for one command, in ns (median of the runs)\n"
              << std::format("{:<16}{:>9}{:>9}{:>9}{:>12}\n", "workload", "p50",
                             "p99", "p99.9", "slowest");
    for (const Result& result : results) {
        std::cout << std::format("{:<16}{:>9.0f}{:>9.0f}{:>9.0f}{:>12.0f}\n",
                                 result.name, median(result.p50),
                                 median(result.p99), median(result.p99_9),
                                 median(result.slowest));
    }
}

// ---- What this program can do ----

void run_all(int commands, int runs) {
    if (runs < 1) throw std::invalid_argument("needs at least 1 run");
    print_setup(commands, runs);

    std::vector<Result> results;
    for (const Recipe& recipe : kRecipes) {
        std::cerr << "Running " << recipe.name << "...\n";
        results.push_back(measure(WorkloadMaker(recipe).make(commands), runs));
    }
    print_results(results, commands);
}

// Repeats one workload for 20 seconds, so that a profiler can watch it.
void run_for_profiler(std::string_view name) {
    const auto recipe =
        std::find_if(kRecipes.begin(), kRecipes.end(),
                     [name](const Recipe& r) { return r.name == name; });
    if (recipe == kRecipes.end()) {
        throw std::invalid_argument(std::format("no workload called {}", name));
    }

    const Workload workload = WorkloadMaker(*recipe).make(kCommands);
    const auto end = Clock::now() + std::chrono::seconds(20);
    Counts counts;
    while (Clock::now() < end) time_together(workload, counts);
}

}  // namespace
}  // namespace bench

// benchmark                      measures every workload 10 times
// benchmark 3                    measures every workload 3 times
// benchmark check                a quick test that the benchmark still works
// benchmark profile few-levels   repeats one workload for a profiler
int main(int argc, char* argv[]) {
    try {
        const std::vector<std::string> arguments(argv + 1, argv + argc);
        if (arguments.size() == 2 && arguments[0] == "profile") {
            bench::run_for_profiler(arguments[1]);
        } else if (arguments.size() == 1 && arguments[0] == "check") {
            bench::run_all(20'000, 1);
        } else {
            const int runs = arguments.empty() ? 10 : std::stoi(arguments[0]);
            bench::run_all(bench::kCommands, runs);
        }
    } catch (const std::exception& error) {
        std::cerr << "Benchmark failed: " << error.what() << "\n";
        std::cerr << "Usage: benchmark [runs], benchmark check, or "
                     "benchmark profile <workload>\n";
        return 1;
    }
}