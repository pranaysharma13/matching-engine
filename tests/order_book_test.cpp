#include "lob/order_book.hpp"

#include <gtest/gtest.h>

#include <vector>

namespace lob {
namespace {

using Events = std::vector<Event>;

class OrderBookTest : public ::testing::Test {
protected:
    void buy(OrderId id, Quantity quantity, Price price) {
        book.add_limit({id, Side::Buy, price, quantity});
    }
    void sell(OrderId id, Quantity quantity, Price price) {
        book.add_limit({id, Side::Sell, price, quantity});
    }

    Events events;
    OrderBook book{[this](const Event& event) { events.push_back(event); }};
};

// ---- Limit orders ----

TEST_F(OrderBookTest, StartsEmpty) {
    EXPECT_EQ(book.best_bid(), std::nullopt);
    EXPECT_EQ(book.best_ask(), std::nullopt);
}

TEST_F(OrderBookTest, OrdersThatDoNotCrossWait) {
    buy(1, 100, 10050);
    sell(2, 80, 10052);

    EXPECT_EQ(book.best_bid(), 10050);
    EXPECT_EQ(book.best_ask(), 10052);
    EXPECT_EQ(events, (Events{Accepted{1}, Accepted{2}}));
}

// The example from the chat: A to F are orders 1 to 6, and G is order 7.
TEST_F(OrderBookTest, BuySweepsTwoLevelsThenWaits) {
    buy(1, 100, 10050);
    buy(2, 50, 10050);
    buy(3, 200, 10049);
    sell(4, 80, 10052);
    sell(5, 120, 10053);
    sell(6, 100, 10055);
    events.clear();

    buy(7, 250, 10053);

    EXPECT_EQ(events, (Events{Accepted{7},
                              Trade{4, 7, 10052, 80},
                              Trade{5, 7, 10053, 120}}));
    EXPECT_EQ(book.best_bid(), 10053);
    EXPECT_EQ(book.quantity_at(Side::Buy, 10053), 50);
    EXPECT_EQ(book.best_ask(), 10055);
}

TEST_F(OrderBookTest, SellTakesBestPriceThenOldestOrder) {
    buy(1, 100, 10050);
    buy(2, 50, 10050);
    buy(3, 50, 10053);
    events.clear();

    sell(4, 120, 10050);

    EXPECT_EQ(events, (Events{Accepted{4},
                              Trade{3, 4, 10053, 50},
                              Trade{1, 4, 10050, 70}}));
    EXPECT_EQ(book.best_bid(), 10050);
    EXPECT_EQ(book.quantity_at(Side::Buy, 10050), 80);
}

TEST_F(OrderBookTest, RejectsBadOrders) {
    buy(1, 100, 10050);
    events.clear();

    buy(1, 10, 10049);                // ID already waiting
    buy(2, 0, 10050);                 // zero quantity
    buy(3, 10, 0);                    // zero price
    buy(4, kMaxQuantity + 1, 10050);  // too large
    book.add_market(1, Side::Buy, 10);
    book.add_ioc({5, Side::Buy, 10050, 0});

    EXPECT_EQ(events, (Events{Rejected{1}, Rejected{2}, Rejected{3},
                              Rejected{4}, Rejected{1}, Rejected{5}}));
    EXPECT_EQ(book.quantity_at(Side::Buy, 10050), 100);
}

// ---- Cancels ----

TEST_F(OrderBookTest, CancelFromTheMiddleKeepsTheOthersInOrder) {
    buy(1, 10, 10050);
    buy(2, 20, 10050);
    buy(3, 30, 10050);
    events.clear();

    book.cancel(2);
    sell(4, 40, 10050);

    EXPECT_EQ(events, (Events{Cancelled{2, 20},
                              Accepted{4},
                              Trade{1, 4, 10050, 10},
                              Trade{3, 4, 10050, 30}}));
    EXPECT_EQ(book.best_bid(), std::nullopt);
}

TEST_F(OrderBookTest, CancellingTheLastOrderAtAPriceMovesTheBestPrice) {
    sell(1, 10, 10052);
    sell(2, 10, 10053);

    book.cancel(1);

    EXPECT_EQ(book.best_ask(), 10053);
    EXPECT_EQ(book.quantity_at(Side::Sell, 10052), 0);
}

TEST_F(OrderBookTest, CancelAfterAPartialFillReportsWhatWasLeft) {
    buy(1, 100, 10050);
    sell(2, 30, 10050);
    events.clear();

    book.cancel(1);

    EXPECT_EQ(events, (Events{Cancelled{1, 70}}));
}

TEST_F(OrderBookTest, RejectsCancelOfAnOrderThatIsNotWaiting) {
    buy(1, 10, 10050);
    sell(2, 10, 10050);  // fills order 1
    buy(3, 10, 10050);
    book.cancel(3);
    events.clear();

    book.cancel(1);   // already filled
    book.cancel(3);   // already cancelled
    book.cancel(99);  // never seen

    EXPECT_EQ(events, (Events{CancelRejected{1}, CancelRejected{3},
                              CancelRejected{99}}));
}

// ---- Market orders ----

TEST_F(OrderBookTest, MarketBuySweepsThenCancelsTheRest) {
    sell(1, 80, 10052);
    sell(2, 20, 10099);
    events.clear();

    book.add_market(3, Side::Buy, 150);

    EXPECT_EQ(events, (Events{Accepted{3},
                              Trade{1, 3, 10052, 80},
                              Trade{2, 3, 10099, 20},
                              Cancelled{3, 50}}));
    EXPECT_EQ(book.best_bid(), std::nullopt);
    EXPECT_EQ(book.best_ask(), std::nullopt);
}

TEST_F(OrderBookTest, MarketSellTakesTheHighestBidsFirst) {
    buy(1, 50, 1);
    buy(2, 50, 10050);
    events.clear();

    book.add_market(3, Side::Sell, 60);

    EXPECT_EQ(events, (Events{Accepted{3},
                              Trade{2, 3, 10050, 50},
                              Trade{1, 3, 1, 10}}));
    EXPECT_EQ(book.quantity_at(Side::Buy, 1), 40);
}

TEST_F(OrderBookTest, MarketOrderOnAnEmptyBookIsCancelled) {
    book.add_market(1, Side::Buy, 10);

    EXPECT_EQ(events, (Events{Accepted{1}, Cancelled{1, 10}}));
}

// ---- Immediate-or-cancel orders ----

TEST_F(OrderBookTest, IocStopsAtItsPriceAndNeverWaits) {
    sell(1, 80, 10052);
    sell(2, 100, 10055);
    events.clear();

    book.add_ioc({3, Side::Buy, 10053, 100});

    EXPECT_EQ(events, (Events{Accepted{3},
                              Trade{1, 3, 10052, 80},
                              Cancelled{3, 20}}));
    EXPECT_EQ(book.best_bid(), std::nullopt);
    EXPECT_EQ(book.best_ask(), 10055);
}

TEST_F(OrderBookTest, IocThatFillsCompletelyCancelsNothing) {
    buy(1, 100, 10050);
    events.clear();

    book.add_ioc({2, Side::Sell, 10050, 100});

    EXPECT_EQ(events, (Events{Accepted{2}, Trade{1, 2, 10050, 100}}));
}

// ---- Order changes ----

TEST_F(OrderBookTest, ModifyGoesToTheBackOfTheQueue) {
    buy(1, 100, 10050);
    buy(2, 50, 10050);
    events.clear();

    book.modify(1, 10050, 100);  // same values, but its place is lost
    sell(3, 60, 10050);

    EXPECT_EQ(events, (Events{Modified{1},
                              Accepted{3},
                              Trade{2, 3, 10050, 50},
                              Trade{1, 3, 10050, 10}}));
}

TEST_F(OrderBookTest, ModifyToACrossingPriceTradesThenWaits) {
    buy(1, 100, 10050);
    sell(2, 30, 10052);
    events.clear();

    book.modify(1, 10052, 80);

    EXPECT_EQ(events, (Events{Modified{1}, Trade{2, 1, 10052, 30}}));
    EXPECT_EQ(book.best_bid(), 10052);
    EXPECT_EQ(book.quantity_at(Side::Buy, 10052), 50);
    EXPECT_EQ(book.quantity_at(Side::Buy, 10050), 0);
}

TEST_F(OrderBookTest, RejectedModifyLeavesTheBookAlone) {
    buy(1, 100, 10050);
    buy(2, 50, 10050);
    events.clear();

    book.modify(99, 10050, 10);               // never seen
    book.modify(1, 0, 10);                    // zero price
    book.modify(1, 10050, 0);                 // zero quantity
    book.modify(1, 10050, kMaxQuantity + 1);  // too large
    sell(3, 10, 10050);                       // order 1 is still first in line

    EXPECT_EQ(events, (Events{ModifyRejected{99}, ModifyRejected{1},
                              ModifyRejected{1}, ModifyRejected{1},
                              Accepted{3}, Trade{1, 3, 10050, 10}}));
}

}  // namespace
}  // namespace lob