#pragma once

#include <algorithm>
#include <optional>
#include <vector>

#include "lob/types.hpp"
#include "random_orders.hpp"

namespace lob {

// A slow matching engine that is simple enough to check by reading it.
// Waiting orders sit in one plain list, oldest first, and every question is
// answered by looking through the whole list.
class ReferenceBook {
public:
    // Carries out one command and returns everything that happened.
    std::vector<Event> run(const Command& command) {
        const auto [action, id, side, price, quantity] = command;
        const bool waiting = find(id) != orders_.end();
        const bool good_price = action == Action::Market || price >= 1;
        const bool good_quantity = quantity >= 1 && quantity <= kMaxQuantity;
        const bool good = good_price && good_quantity;

        if (action == Action::Cancel) {
            if (!waiting) return {CancelRejected{id}};
            return {Cancelled{id, take_out(id).quantity}};
        }

        if (action == Action::Modify) {
            if (!waiting || !good) return {ModifyRejected{id}};
            const Side old_side = take_out(id).side;
            std::vector<Event> events{Modified{id}};
            const Quantity left = trade(id, old_side, price, quantity, events);
            if (left > 0) orders_.push_back({id, old_side, price, left});
            return events;
        }

        if (waiting || !good) return {Rejected{id}};
        std::vector<Event> events{Accepted{id}};
        std::optional<Price> limit;  // a market order has no limit
        if (action != Action::Market) limit = price;

        const Quantity left = trade(id, side, limit, quantity, events);
        if (left > 0 && action == Action::Limit) {
            orders_.push_back({id, side, price, left});
        } else if (left > 0) {
            events.push_back(Cancelled{id, left});
        }
        return events;
    }

    std::optional<Price> best_price(Side side) const {
        std::optional<Price> best;
        for (const Order& order : orders_) {
            if (order.side != side) continue;
            if (!best || is_better(order, *best)) best = order.price;
        }
        return best;
    }

    Quantity quantity_at(Side side, Price price) const {
        Quantity total = 0;
        for (const Order& order : orders_) {
            if (order.side == side && order.price == price) {
                total += order.quantity;
            }
        }
        return total;
    }

private:
    using Orders = std::vector<Order>;

    // Buyers compete by paying more, sellers by asking less.
    static bool is_better(const Order& order, Price price) {
        return order.side == Side::Buy ? order.price > price
                                       : order.price < price;
    }

    Orders::iterator find(OrderId id) {
        return std::find_if(
            orders_.begin(), orders_.end(),
            [id](const Order& order) { return order.id == id; });
    }

    Order take_out(OrderId id) {
        const auto found = find(id);
        const Order order = *found;
        orders_.erase(found);
        return order;
    }

    // Trades with one waiting order at a time. Returns what is left.
    Quantity trade(OrderId id, Side side, std::optional<Price> limit,
                   Quantity quantity, std::vector<Event>& events) {
        while (quantity > 0) {
            const auto maker = best_match(side, limit);
            if (maker == orders_.end()) break;

            const Quantity filled = std::min(quantity, maker->quantity);
            events.push_back(Trade{maker->id, id, maker->price, filled});
            quantity -= filled;
            maker->quantity -= filled;
            if (maker->quantity == 0) orders_.erase(maker);
        }
        return quantity;
    }

    // Only a strictly better price replaces the best so far. The list is
    // oldest first, so the oldest order wins a tie.
    Orders::iterator best_match(Side side, std::optional<Price> limit) {
        auto best = orders_.end();
        for (auto order = orders_.begin(); order != orders_.end(); ++order) {
            if (order->side == side) continue;
            if (limit && side == Side::Buy && order->price > *limit) continue;
            if (limit && side == Side::Sell && order->price < *limit) continue;
            if (best == orders_.end() || is_better(*order, best->price)) {
                best = order;
            }
        }
        return best;
    }

    Orders orders_;
};

}  // namespace lob