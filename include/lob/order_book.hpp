#pragma once

#include <functional>
#include <list>
#include <map>
#include <optional>
#include <unordered_map>

#include "lob/types.hpp"

namespace lob {

class OrderBook {
public:
    using EventHandler = std::function<void(const Event&)>;

    explicit OrderBook(EventHandler on_event);

    void add_limit(Order order);

    std::optional<Price> best_bid() const;
    std::optional<Price> best_ask() const;
    Quantity quantity_at(Side side, Price price) const;

private:
    using Queue = std::list<Order>;  // oldest order at the front
    using Bids = std::map<Price, Queue, std::greater<Price>>;  // highest first
    using Asks = std::map<Price, Queue, std::less<Price>>;     // lowest first

    struct Location {
        Side side;
        Price price;
        Queue::iterator position;
    };

    template <typename Levels>
    void match(Order& taker, Levels& levels);

    template <typename Levels>
    void rest(const Order& order, Levels& levels);

    Bids bids_;
    Asks asks_;
    std::unordered_map<OrderId, Location> resting_;
    EventHandler on_event_;
};

}  // namespace lob
