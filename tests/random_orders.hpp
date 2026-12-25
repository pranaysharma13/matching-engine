#pragma once

#include <algorithm>
#include <cstdint>
#include <limits>
#include <random>
#include <vector>

#include "lob/types.hpp"

namespace lob {

enum class Action { Limit, Ioc, Market, Cancel, Modify };

// One instruction for an order book. An action ignores fields it doesn't need.
struct Command {
    Action action;
    OrderId id;
    Side side;
    Price price;
    Quantity quantity;
};

// Makes up commands. The same seed always gives the same commands.
class RandomOrders {
public:
    explicit RandomOrders(std::uint64_t seed) : random_(seed) {}

    Command next() {
        const Action action = pick_action();
        const bool is_new =
            action != Action::Cancel && action != Action::Modify;
        const OrderId id = is_new ? new_id() : recent_id();
        const Side side = chance(50) ? Side::Buy : Side::Sell;
        const Price price = pick_price(side);
        const Quantity quantity = pick_quantity(action);
        return {action, id, side, price, quantity};
    }

    // The highest ID given to a new order so far.
    OrderId last_id() const { return last_id_; }

    // Every price at which one of these orders can wait.
    static const std::vector<Price>& prices() {
        static const std::vector<Price> all = [] {
            std::vector<Price> list{1, kHuge};
            for (Price price = kLow; price <= kHigh; ++price) {
                list.push_back(price);
            }
            return list;
        }();
        return all;
    }

private:
    // A narrow range, so that orders often share a price or trade.
    static constexpr Price kLow = 9990;
    static constexpr Price kHigh = 10010;
    static constexpr Price kHuge = std::numeric_limits<Price>::max();

    // A number from low to high. std::uniform_int_distribution would be the
    // usual choice, but its results can differ between Mac and Linux.
    std::int64_t between(std::int64_t low, std::int64_t high) {
        const auto choices = static_cast<std::uint64_t>(high - low + 1);
        return low + static_cast<std::int64_t>(random_() % choices);
    }

    bool chance(int percent) { return between(1, 100) <= percent; }

    Action pick_action() {
        const auto roll = between(1, 100);
        if (roll <= 55) return Action::Limit;
        if (roll <= 62) return Action::Ioc;
        if (roll <= 67) return Action::Market;
        if (roll <= 85) return Action::Cancel;
        return Action::Modify;
    }

    OrderId new_id() {
        const bool repeat = chance(3);  // possibly a duplicate
        const OrderId id = repeat ? recent_id() : last_id_ + 1;
        last_id_ = std::max(last_id_, id);
        return id;
    }

    // Often still waiting, sometimes already gone, sometimes never used.
    OrderId recent_id() {
        const auto newest = static_cast<std::int64_t>(last_id_) + 1;
        return static_cast<OrderId>(
            between(std::max<std::int64_t>(1, newest - 60), newest));
    }

    // Buyers mostly offer less than sellers ask, so orders build up. The
    // ranges overlap in the middle, so many still trade.
    Price pick_price(Side side) {
        if (chance(98)) {
            return side == Side::Buy ? between(kLow, kLow + 12)
                                     : between(kHigh - 12, kHigh);
        }
        const std::vector<Price> unusual{-1, 0, 1, kHuge};
        return unusual[random_() % unusual.size()];
    }

    Quantity pick_quantity(Action action) {
        // Now and then, a market order big enough to empty one side.
        if (action == Action::Market && chance(20)) return kMaxQuantity;
        if (chance(99)) return between(1, 20);
        const std::vector<Quantity> unusual{-1, 0, kMaxQuantity,
                                            kMaxQuantity + 1};
        return unusual[random_() % unusual.size()];
    }

    std::mt19937_64 random_;
    OrderId last_id_ = 0;
};

}  // namespace lob