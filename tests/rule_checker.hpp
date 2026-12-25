#pragma once

#include <gtest/gtest.h>

#include <map>
#include <variant>
#include <vector>

#include "lob/order_book.hpp"
#include "random_orders.hpp"

namespace lob {

// Checks rules that must hold for any correct book. It only watches what the
// real book reports, so it doesn't rely on the reference book being right.
class RuleChecker {
public:
    void check(const Command& command, const std::vector<Event>& events,
               const OrderBook& book) {
        for (const Event& event : events) follow(command, event);

        const auto bid = book.best_bid();
        const auto ask = book.best_ask();
        if (bid && ask) {
            EXPECT_LT(*bid, *ask) << "a buyer and a seller should have traded";
        }

        // Each trade uses quantity from a buyer and a seller, so it counts
        // twice.
        EXPECT_EQ(submitted_, 2 * traded_ + cancelled_ + resting_in(book))
            << "some quantity was lost or created";
    }

private:
    void follow(const Command& command, const Event& event) {
        if (const auto* accepted = std::get_if<Accepted>(&event)) {
            start(accepted->id, command.quantity);
        } else if (const auto* modified = std::get_if<Modified>(&event)) {
            // A change cancels what was left and submits the new quantity.
            stop(modified->id, left_[modified->id]);
            start(modified->id, command.quantity);
        } else if (const auto* cancelled = std::get_if<Cancelled>(&event)) {
            stop(cancelled->id, cancelled->quantity);
        } else if (const auto* trade = std::get_if<Trade>(&event)) {
            fill(trade->maker, trade->quantity);
            fill(trade->taker, trade->quantity);
            traded_ += trade->quantity;
        }
    }

    void start(OrderId id, Quantity quantity) {
        left_[id] = quantity;
        submitted_ += quantity;
    }

    void stop(OrderId id, Quantity quantity) {
        EXPECT_EQ(left_[id], quantity) << "wrong quantity left on #" << id;
        left_[id] = 0;
        cancelled_ += quantity;
    }

    // A finished order has nothing left, so it can't trade again.
    void fill(OrderId id, Quantity quantity) {
        EXPECT_GT(quantity, 0);
        EXPECT_LE(quantity, left_[id]) << "#" << id << " traded too much";
        left_[id] -= quantity;
    }

    static Quantity resting_in(const OrderBook& book) {
        Quantity total = 0;
        for (const Price price : RandomOrders::prices()) {
            total += book.quantity_at(Side::Buy, price);
            total += book.quantity_at(Side::Sell, price);
        }
        return total;
    }

    std::map<OrderId, Quantity> left_;  // zero once an order is finished
    Quantity submitted_ = 0;
    Quantity traded_ = 0;
    Quantity cancelled_ = 0;
};

}  // namespace lob