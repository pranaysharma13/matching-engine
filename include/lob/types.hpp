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

using Event = std::variant<Accepted, Rejected, Trade>;

}  // namespace lob
