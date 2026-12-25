# Matching engine

A limit order book and matching engine in C++20. It handles one symbol on one
thread and fills orders by best price first, then oldest order first.

## What it supports

| Order | What it does |
|---|---|
| Limit | Trades at its price or better, then waits with what is left |
| Market | Trades at any price, then cancels what is left |
| Immediate-or-cancel | Trades at its price or better, then cancels what is left |
| Cancel | Removes a waiting order |
| Modify | Cancels and re-adds, so the order loses its place in the queue |

Prices are whole cents, never `double`, so equal prices always compare equal.
A trade happens at the price of the order that was already waiting.

## Design

| Part | Structure | Why |
|---|---|---|
| Price levels | `std::map` | Keeps prices sorted, so the best one is first |
| Queue at each price | `std::list` | Removing one order leaves the others in place |
| Order lookup | `std::unordered_map` | Finds an order by ID without searching the book |

## Build and test

You need CMake 3.25 or newer, Ninja and a C++20 compiler. The debug build also
turns on AddressSanitizer and UndefinedBehaviorSanitizer.

```bash
cmake --preset debug
cmake --build --preset debug
ctest --preset debug
```

Use `release` instead of `debug` for the optimized build.