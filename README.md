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

## Speed

These numbers are the baseline, from before any optimization. To measure your
own machine:

```bash
cmake --preset release && cmake --build --preset release &&
  ./build/release/benchmark
```

Measured on a MacBook Air (Apple M1) with macOS 27.2.1 and Apple Clang 21.0.0,
using `-O3 -DNDEBUG`. The benchmark ran three times, and each number is the
middle one of the three.

| Workload | Million commands per second | p50 | p99 | p99.9 |
|---|---|---|---|---|
| `mostly-adds` | 8.83 | 83 ns | 458 ns | 666 ns |
| `mostly-cancels` | 6.46 | 125 ns | 541 ns | 792 ns |
| `heavy-matching` | 9.58 | 83 ns | 292 ns | 417 ns |
| `few-levels` | 13.39 | 83 ns | 125 ns | 167 ns |
| `many-levels` | 6.53 | 166 ns | 250 ns | 292 ns |

p99 is the time that 99% of commands don't exceed.

| Workload | Commands | Prices on each side | Waiting orders |
|---|---|---|---|
| `mostly-adds` | 70% new, 30% cancel | 100 | 10,000, growing to 210,000 |
| `mostly-cancels` | 30% new, 70% cancel | 100 | 210,000, shrinking to 10,000 |
| `heavy-matching` | 60% new, 40% trade at once | 100 | about 10,000 |
| `few-levels` | 50% new, 50% cancel | 10 | about 10,000 |
| `many-levels` | 50% new, 50% cancel | 10,000 | about 10,000 |

**How it is measured**

- Each run times 500,000 commands and is repeated 10 times. The commands are
  made in advance from a fixed seed, and filling the book isn't timed.
- The time covers reading a command, the engine's work and a callback that
  counts events.
- Speed comes from timing all the commands together. The other columns come from
  separate runs that time each command alone.
- After every run, the accepted, cancelled and traded amounts must match what
  the commands should produce.

**What to keep in mind**

- This Mac's clock moves in steps of about 42 ns, and each time includes about
  one clock reading (21 to 37 ns). So p50 is only a rough figure.
- The three rounds agreed within about 3%, except `mostly-cancels`, which varied
  by 12%.
- In `mostly-adds`, the slowest single command took about 4 ms. That happens
  when the order lookup table grows and has to move every entry.
- The orders are made up, so a real market would give different numbers. Market
  orders and order changes aren't measured.