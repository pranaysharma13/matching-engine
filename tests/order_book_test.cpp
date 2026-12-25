#include "lob/order_book.hpp"

#include <gtest/gtest.h>

#include <vector>

namespace lob {
namespace {

class OrderBookTest : public ::testing::Test {
protected:
    void buy(OrderId id, Quantity quantity, Price price) {
        book.add_limit({id, Side::Buy, price, quantity});
    }
    void sell(OrderId id, Quantity quantity, Price price) {
        book.add_limit({id, Side::Sell, price, quantity});
    }

    std::vector<Event> events;
    OrderBook book{[this](const Event& event) { events.push_back(event); }};
};

TEST_F(OrderBookTest, StartsEmpty) {
    EXPECT_EQ(book.best_bid(), std::nullopt);
    EXPECT_EQ(book.best_ask(), std::nullopt);
}

TEST_F(OrderBookTest, OrdersThatDoNotCrossWait) {
    buy(1, 100, 10050);
    sell(2, 80, 10052);

    EXPECT_EQ(book.best_bid(), 10050);
    EXPECT_EQ(book.best_ask(), 10052);
    EXPECT_EQ(events, (std::vector<Event>{Accepted{1}, Accepted{2}}));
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

    EXPECT_EQ(events, (std::vector<Event>{Accepted{7},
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

    EXPECT_EQ(events, (std::vector<Event>{Accepted{4},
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

    EXPECT_EQ(events, (std::vector<Event>{Rejected{1}, Rejected{2},
                                          Rejected{3}, Rejected{4}}));
    EXPECT_EQ(book.quantity_at(Side::Buy, 10050), 100);
}

}  // namespace
}  // namespace lob
