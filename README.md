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

## How it is tested

- **Worked examples:** `order_book_test.cpp` checks cases worked out by hand.
- **Random comparison:** `random_test.cpp` sends the same random orders to this
  engine and to a slow, simple reference version. After every command, both must
  report the same events, best prices and quantity at each price.
- **Rules:** after every command, the best bid must be below the best ask, and
  submitted quantity must equal 2 x traded + cancelled + still waiting. Each
  trade counts twice because it uses quantity from a buyer and a seller. An
  order change counts as a cancel plus a new submission.

A normal run sends 25,000 random commands. To send 1,000,000:

```bash
LOB_RUNS=1000 ./build/release/random_tests
```

A failure prints its seed. The same seed gives the same orders on Mac and Linux,
so `LOB_SEED=17 ./build/debug/random_tests` replays seed 17 exactly.