#include "lob/order_book.hpp"

#include <algorithm>
#include <iterator>
#include <limits>
#include <utility>

namespace lob {

namespace {

bool is_valid(Price price, Quantity quantity) {
    return price > 0 && quantity > 0 && quantity <= kMaxQuantity;
}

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

// ---- What callers can do ----

void OrderBook::add_limit(Order order) {
    if (!accept(order)) return;
    match(order);
    if (order.quantity > 0) rest(order);
}

void OrderBook::add_ioc(Order order) {
    if (!accept(order)) return;
    match(order);
    if (order.quantity > 0) on_event_(Cancelled{order.id, order.quantity});
}

// A market order is an IOC order at a price that crosses every waiting order.
void OrderBook::add_market(OrderId id, Side side, Quantity quantity) {
    const Price any_price =
        side == Side::Buy ? std::numeric_limits<Price>::max() : 1;
    add_ioc({id, side, any_price, quantity});
}

void OrderBook::cancel(OrderId id) {
    const auto found = resting_.find(id);
    if (found == resting_.end()) {
        on_event_(CancelRejected{id});
        return;
    }
    const Order order = remove(found);
    on_event_(Cancelled{id, order.quantity});
}

void OrderBook::modify(OrderId id, Price new_price, Quantity new_quantity) {
    const auto found = resting_.find(id);
    if (found == resting_.end() || !is_valid(new_price, new_quantity)) {
        on_event_(ModifyRejected{id});
        return;
    }
    Order order = remove(found);
    order.price = new_price;
    order.quantity = new_quantity;
    on_event_(Modified{id});

    match(order);
    if (order.quantity > 0) rest(order);
}

// ---- The steps they are built from ----

bool OrderBook::accept(const Order& order) {
    if (!is_valid(order.price, order.quantity) || resting_.contains(order.id)) {
        on_event_(Rejected{order.id});
        return false;
    }
    on_event_(Accepted{order.id});
    return true;
}

void OrderBook::match(Order& taker) {
    if (taker.side == Side::Buy) {
        match_against(asks_, taker);
    } else {
        match_against(bids_, taker);
    }
}

template <typename Levels>
void OrderBook::match_against(Levels& levels, Order& taker) {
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

void OrderBook::rest(const Order& order) {
    Queue& queue =
        order.side == Side::Buy ? bids_[order.price] : asks_[order.price];
    queue.push_back(order);
    resting_.emplace(order.id,
                     Location{order.side, order.price, std::prev(queue.end())});
}

// Takes a waiting order out of the book and returns a copy of it.
Order OrderBook::remove(Resting::iterator found) {
    const Location location = found->second;
    const Order order = *location.position;

    const auto erase_from = [&location](auto& levels) {
        const auto level = levels.find(location.price);
        level->second.erase(location.position);
        if (level->second.empty()) levels.erase(level);
    };
    if (location.side == Side::Buy) {
        erase_from(bids_);
    } else {
        erase_from(asks_);
    }

    resting_.erase(found);
    return order;
}

// ---- Questions about the book ----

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