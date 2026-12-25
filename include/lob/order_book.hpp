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
        // The handler must not call back into the book: it runs mid-match.
        using EventHandler = std::function<void(const Event&)>;

        explicit OrderBook(EventHandler on_event);

        void add_limit(Order order);   // trades, then waits with what is left
        void add_ioc(Order order);     // trades, then cancels what is left
        void add_market(OrderId id, Side side, Quantity quantity);  // any price

        void cancel(OrderId id);
        // Cancel and re-add, so the order goes to the back of the queue.
        void modify(OrderId id, Price new_price, Quantity new_quantity);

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
        using Resting = std::unordered_map<OrderId, Location>;

        bool accept(const Order& order);
        void match(Order& taker);
        void rest(const Order& order);
        Order remove(Resting::iterator found);

        template <typename Levels>
        void match_against(Levels& levels, Order& taker);

        Bids bids_;
        Asks asks_;
        Resting resting_;
        EventHandler on_event_;
    };

}  // namespace lob