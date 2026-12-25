#pragma once

#include <ostream>

#include "lob/types.hpp"
#include "random_orders.hpp"

// Lets a failed test print "trade: #4 with #7, 80 at 10002" instead of raw
// bytes. GoogleTest finds these functions by itself.
namespace lob {

inline std::ostream& operator<<(std::ostream& out, const Accepted& event) {
    return out << "accepted #" << event.id;
}

inline std::ostream& operator<<(std::ostream& out, const Rejected& event) {
    return out << "rejected #" << event.id;
}

inline std::ostream& operator<<(std::ostream& out, const Trade& event) {
    return out << "trade: #" << event.maker << " with #" << event.taker << ", "
               << event.quantity << " at " << event.price;
}

inline std::ostream& operator<<(std::ostream& out, const Cancelled& event) {
    return out << "cancelled #" << event.id << ", " << event.quantity
               << " left";
}

inline std::ostream& operator<<(std::ostream& out,
                                const CancelRejected& event) {
    return out << "cancel rejected #" << event.id;
}

inline std::ostream& operator<<(std::ostream& out, const Modified& event) {
    return out << "modified #" << event.id;
}

inline std::ostream& operator<<(std::ostream& out,
                                const ModifyRejected& event) {
    return out << "modify rejected #" << event.id;
}

inline std::ostream& operator<<(std::ostream& out, const Command& command) {
    const char* const side = command.side == Side::Buy ? "buy" : "sell";
    switch (command.action) {
        case Action::Limit:
            out << "limit " << side;
            break;
        case Action::Ioc:
            out << "IOC " << side;
            break;
        case Action::Market:
            return out << "market " << side << " #" << command.id << ", "
                       << command.quantity;
        case Action::Cancel:
            return out << "cancel #" << command.id;
        case Action::Modify:
            out << "modify";
            break;
    }
    return out << " #" << command.id << ", " << command.quantity << " at "
               << command.price;
}

}  // namespace lob