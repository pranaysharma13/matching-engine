#include "lob/order_book.hpp"

#include <algorithm>
#include <iterator>
#include <utility>

namespace lob {

namespace {

bool prices_cross(const Order& taker, Price maker_price) {
    return taker.side == Side::Buy ? taker.price >= maker_price
                                   : taker.price <= maker_price;
}

template <typename Levels>
Quantity total_at(const Levels& levels, Price price) {
    const auto level = levels.find(price);
    if (level == levels.end()) return 0;

    Quantity total = 0;
    for (const Order& order : level->second) total += order.quantity;
    return total;
}

}  // namespace

OrderBook::OrderBook(EventHandler on_event) : on_event_(std::move(on_event)) {}

void OrderBook::add_limit(Order order) {
    const bool valid = order.price > 0 && order.quantity > 0 &&
                       order.quantity <= kMaxQuantity;
    if (!valid || resting_.contains(order.id)) {
        on_event_(Rejected{order.id});
        return;
    }
    on_event_(Accepted{order.id});

    if (order.side == Side::Buy) {
        match(order, asks_);
        if (order.quantity > 0) rest(order, bids_);
    } else {
        match(order, bids_);
        if (order.quantity > 0) rest(order, asks_);
    }
}

template <typename Levels>
void OrderBook::match(Order& taker, Levels& levels) {
    while (taker.quantity > 0 && !levels.empty()) {
        const auto best = levels.begin();
        if (!prices_cross(taker, best->first)) break;

        Queue& queue = best->second;
        Order& maker = queue.front();
        const Quantity filled = std::min(taker.quantity, maker.quantity);

        taker.quantity -= filled;
        maker.quantity -= filled;
        on_event_(Trade{maker.id, taker.id, maker.price, filled});

        if (maker.quantity == 0) {
            resting_.erase(maker.id);
            queue.pop_front();
            if (queue.empty()) levels.erase(best);
        }
    }
}

template <typename Levels>
void OrderBook::rest(const Order& order, Levels& levels) {
    Queue& queue = levels[order.price];
    queue.push_back(order);
    resting_.emplace(order.id,
                     Location{order.side, order.price, std::prev(queue.end())});
}

std::optional<Price> OrderBook::best_bid() const {
    if (bids_.empty()) return std::nullopt;
    return bids_.begin()->first;
}

std::optional<Price> OrderBook::best_ask() const {
    if (asks_.empty()) return std::nullopt;
    return asks_.begin()->first;
}

Quantity OrderBook::quantity_at(Side side, Price price) const {
    return side == Side::Buy ? total_at(bids_, price) : total_at(asks_, price);
}

}  // namespace lob
