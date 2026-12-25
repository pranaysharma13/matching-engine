#include <gtest/gtest.h>

#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <optional>
#include <set>
#include <string>
#include <variant>
#include <vector>

#include "lob/order_book.hpp"
#include "printing.hpp"
#include "random_orders.hpp"
#include "reference_book.hpp"
#include "rule_checker.hpp"

namespace lob {
namespace {

constexpr int kCommandsPerSeed = 1000;

// How often the random orders reached each part of the engine.
struct Counts {
    int commands = 0;
    int trades = 0;
    int sweeps = 0;  // one order traded at two or more prices
    int cancels = 0;
    int changes = 0;
    int changes_that_traded = 0;
    int refusals = 0;
};

void count(const std::vector<Event>& events, Counts& counts) {
    std::set<Price> prices;
    for (const Event& event : events) {
        if (const auto* trade = std::get_if<Trade>(&event)) {
            ++counts.trades;
            prices.insert(trade->price);
        }
    }
    const Event& first = events.front();
    const bool changed = std::holds_alternative<Modified>(first);

    ++counts.commands;
    if (prices.size() >= 2) ++counts.sweeps;
    if (changed) ++counts.changes;
    if (changed && !prices.empty()) ++counts.changes_that_traded;
    if (std::holds_alternative<Cancelled>(first)) ++counts.cancels;
    if (std::holds_alternative<Rejected>(first) ||
        std::holds_alternative<CancelRejected>(first) ||
        std::holds_alternative<ModifyRejected>(first)) {
        ++counts.refusals;
    }
}

void send(const Command& command, OrderBook& book) {
    const auto [action, id, side, price, quantity] = command;
    switch (action) {
        case Action::Limit:
            book.add_limit({id, side, price, quantity});
            break;
        case Action::Ioc:
            book.add_ioc({id, side, price, quantity});
            break;
        case Action::Market:
            book.add_market(id, side, quantity);
            break;
        case Action::Cancel:
            book.cancel(id);
            break;
        case Action::Modify:
            book.modify(id, price, quantity);
            break;
    }
}

void expect_same_book(const OrderBook& book, const ReferenceBook& reference) {
    EXPECT_EQ(book.best_bid(), reference.best_price(Side::Buy));
    EXPECT_EQ(book.best_ask(), reference.best_price(Side::Sell));
    for (const Side side : {Side::Buy, Side::Sell}) {
        for (const Price price : RandomOrders::prices()) {
            EXPECT_EQ(book.quantity_at(side, price),
                      reference.quantity_at(side, price))
                << "at price " << price;
        }
    }
}

// Sends the same random commands to both books, and stops at the first
// difference.
void compare_books(std::uint64_t seed, Counts& counts) {
    SCOPED_TRACE("Replay with: LOB_SEED=" + std::to_string(seed) +
                 " ./build/debug/random_tests");

    std::vector<Event> events;
    OrderBook book([&events](const Event& event) { events.push_back(event); });
    ReferenceBook reference;
    RuleChecker rules;

    const auto run = [&](const Command& command) {
        events.clear();
        send(command, book);
        EXPECT_EQ(events, reference.run(command));
        expect_same_book(book, reference);
        rules.check(command, events, book);
    };

    RandomOrders orders(seed);
    for (int number = 1; number <= kCommandsPerSeed; ++number) {
        const Command command = orders.next();
        run(command);
        if (::testing::Test::HasFailure()) {
            FAIL() << "The books first differ at command " << number << ": "
                   << command;
        }
        count(events, counts);
    }

    // Cancel everything. An order that got lost inside a book shows up here.
    for (OrderId id = 1; id <= orders.last_id(); ++id) {
        run({Action::Cancel, id, Side::Buy, 0, 0});
        if (::testing::Test::HasFailure()) return;
    }
    EXPECT_EQ(book.best_bid(), std::nullopt);
    EXPECT_EQ(book.best_ask(), std::nullopt);
}

// Reads a whole number from an environment variable, such as LOB_SEED=17.
std::optional<std::uint64_t> setting(const char* name) {
    const char* const text = std::getenv(name);
    if (text == nullptr) return std::nullopt;
    return std::stoull(text);
}

TEST(RandomOrders, RealBookMatchesReferenceBook) {
    const auto chosen = setting("LOB_SEED");
    const std::uint64_t first = chosen.value_or(1);
    const std::uint64_t runs = setting("LOB_RUNS").value_or(chosen ? 1 : 25);

    Counts counts;
    for (std::uint64_t seed = first; seed < first + runs; ++seed) {
        // If a bug crashes the program, replay the last seed shown.
        std::cout << "\rSeed " << seed << std::flush;
        compare_books(seed, counts);
        if (HasFailure()) return;
    }

    std::cout << "\nCommands: " << counts.commands
              << "\nTrades: " << counts.trades << "\nSweeps: " << counts.sweeps
              << "\nCancels: " << counts.cancels
              << "\nChanges: " << counts.changes << " ("
              << counts.changes_that_traded << " traded)"
              << "\nRefusals: " << counts.refusals << "\n";

    // A test that never reaches the matching code proves nothing.
    EXPECT_GT(counts.trades, 0);
    EXPECT_GT(counts.sweeps, 0);
    EXPECT_GT(counts.cancels, 0);
    EXPECT_GT(counts.changes_that_traded, 0);
    EXPECT_GT(counts.refusals, 0);
}

TEST(RandomOrders, SameSeedGivesSameEvents) {
    const auto all_events = [](std::uint64_t seed) {
        std::vector<Event> events;
        OrderBook book([&events](const Event& e) { events.push_back(e); });
        RandomOrders orders(seed);
        for (int i = 0; i < kCommandsPerSeed; ++i) send(orders.next(), book);
        return events;
    };

    EXPECT_EQ(all_events(1), all_events(1));
    EXPECT_NE(all_events(1), all_events(2));
}

}  // namespace
}  // namespace lob