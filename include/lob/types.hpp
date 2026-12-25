#pragma once

#include <cstdint>
#include <variant>

namespace lob {

    using OrderId = std::uint64_t;
    using Price = std::int64_t;     // in cents: $100.50 is 10050
    using Quantity = std::int64_t;

    inline constexpr Quantity kMaxQuantity = 1'000'000'000;

    enum class Side { Buy, Sell };

    struct Order {
        OrderId id;
        Side side;
        Price price;
        Quantity quantity;
    };

    // What the book reports back.
    struct Accepted {
        OrderId id;
        bool operator==(const Accepted&) const = default;
    };

    struct Rejected {
        OrderId id;
        bool operator==(const Rejected&) const = default;
    };

    struct Trade {
        OrderId maker;  // the order that was waiting
        OrderId taker;  // the order that just arrived
        Price price;
        Quantity quantity;
        bool operator==(const Trade&) const = default;
    };

    struct Cancelled {
        OrderId id;
        Quantity quantity;  // how much was left when it was cancelled
        bool operator==(const Cancelled&) const = default;
    };

    struct CancelRejected {
        OrderId id;
        bool operator==(const CancelRejected&) const = default;
    };

    struct Modified {
        OrderId id;
        bool operator==(const Modified&) const = default;
    };

    struct ModifyRejected {
        OrderId id;
        bool operator==(const ModifyRejected&) const = default;
    };

    using Event = std::variant<Accepted, Rejected, Trade, Cancelled, CancelRejected,
                               Modified, ModifyRejected>;

}  // namespace lob