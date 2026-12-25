#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <random>
#include <string_view>
#include <utility>
#include <vector>

#include "lob/types.hpp"

namespace bench {

// What a workload is made of. New orders wait in the book, because buyers
// always offer less than sellers ask. Commands that are neither new orders nor
// cancels are "takers": orders that trade at once with the waiting ones.
struct Recipe {
    std::string_view name;
    int waiting;  // orders in the book before timing starts
    int new_percent;
    int cancel_percent;
    int levels;  // different prices on each side
};

// "mostly-adds" grows the book from 10,000 to about 210,000 orders, and
// "mostly-cancels" shrinks it back. The others stay close to 10,000.
// "few-levels" and "many-levels" differ only in their number of prices.
inline constexpr std::array<Recipe, 5> kRecipes{{
    {"mostly-adds", 10'000, 70, 30, 100},
    {"mostly-cancels", 210'000, 30, 70, 100},
    {"heavy-matching", 10'000, 60, 0, 100},
    {"few-levels", 10'000, 50, 50, 10},
    {"many-levels", 10'000, 50, 50, 10'000},
}};

enum class Action { Limit, Ioc, Cancel };

struct Command {
    Action action;
    lob::Order order;  // a cancel uses only the ID
};

// What the book must report by the end of a run. The generator works these out
// from the commands alone, without asking the book.
struct Expected {
    std::int64_t accepted = 0;
    std::int64_t cancelled = 0;
    lob::Quantity traded = 0;
};

struct Workload {
    std::string_view name;
    std::vector<Command> setup;     // fills the book before timing starts
    std::vector<Command> commands;  // the part that is timed
    Expected expected;
};

// Makes every command in advance, so that making them is never timed. The same
// recipe always gives the same commands, on Mac and on Linux.
class WorkloadMaker {
public:
    explicit WorkloadMaker(const Recipe& recipe) : recipe_(recipe) {}

    Workload make(int commands) {
        Workload workload{recipe_.name, {}, {}, {}};
        workload.setup.reserve(static_cast<std::size_t>(recipe_.waiting));
        workload.commands.reserve(static_cast<std::size_t>(commands));

        for (int i = 0; i < recipe_.waiting; ++i) {
            workload.setup.push_back(new_order());
        }
        for (int i = 0; i < commands; ++i) {
            workload.commands.push_back(next());
        }
        workload.expected = expected_;
        return workload;
    }

private:
    static constexpr std::uint64_t kSeed = 1;
    static constexpr lob::Price kMiddle = 1'000'000;  // no order waits here

    // std::uniform_int_distribution can give different numbers on Mac and
    // Linux, so this uses the remainder instead.
    std::int64_t between(std::int64_t low, std::int64_t high) {
        const auto choices = static_cast<std::uint64_t>(high - low + 1);
        return low + static_cast<std::int64_t>(random_() % choices);
    }

    lob::Side any_side() {
        return between(0, 1) == 0 ? lob::Side::Buy : lob::Side::Sell;
    }

    Command next() {
        const auto roll = between(1, 100);
        if (roll <= recipe_.new_percent) return new_order();
        if (roll <= recipe_.new_percent + recipe_.cancel_percent) {
            return cancel();
        }
        return taker();
    }

    Command new_order() {
        const lob::Side side = any_side();
        const lob::Price distance = between(1, recipe_.levels);
        const lob::Price price =
            side == lob::Side::Buy ? kMiddle - distance : kMiddle + distance;
        const lob::OrderId id = ++last_id_;
        waiting_.push_back(id);
        ++expected_.accepted;
        return {Action::Limit, {id, side, price, between(1, 100)}};
    }

    // Any waiting order, with equal chances. Workloads with takers have no
    // cancels, so nothing in this list has traded.
    Command cancel() {
        const auto newest = static_cast<std::int64_t>(waiting_.size()) - 1;
        std::swap(waiting_[static_cast<std::size_t>(between(0, newest))],
                  waiting_.back());
        const lob::OrderId id = waiting_.back();
        waiting_.pop_back();
        ++expected_.cancelled;
        return {Action::Cancel, {id, lob::Side::Buy, 0, 0}};
    }

    // Accepts any waiting price. With 60% new orders of up to 100 and 40%
    // takers of up to 150, as much arrives as trades, so the book never runs
    // out and every taker trades in full.
    Command taker() {
        const lob::Side side = any_side();
        const lob::Price price = side == lob::Side::Buy
                                     ? kMiddle + recipe_.levels
                                     : kMiddle - recipe_.levels;
        const lob::Quantity quantity = between(1, 150);
        ++expected_.accepted;
        expected_.traded += quantity;
        return {Action::Ioc, {++last_id_, side, price, quantity}};
    }

    Recipe recipe_;
    std::mt19937_64 random_{kSeed};
    lob::OrderId last_id_ = 0;
    std::vector<lob::OrderId> waiting_;
    Expected expected_;
};

}  // namespace bench