# C++ Backtesting Engine

[![CI](https://github.com/W-McPhail/cpp_backtest/actions/workflows/ci.yml/badge.svg)](https://github.com/W-McPhail/cpp_backtest/actions/workflows/ci.yml)

Runs trading strategies over historical OHLC bars, simulates their orders with commission and slippage, and reports how they did. Written in C++20 with nothing but the standard library. It comes with four strategies and a chart viewer that runs in the browser.

![Chart viewer: candles with trade entries and exits, above the account equity curve](docs/viewer.png)

*SMA crossover on the sample data. Arrows are entries. Circles are exits, labelled with the trade's P&L.*

## Quick start

You need CMake and a C++20 compiler.

```bash
git clone https://github.com/W-McPhail/cpp_backtest.git
cd cpp_backtest
cmake -B build
cmake --build build --config Release
./build/backtester --bar 15m --commission 2 --slippage 0.0001
```

```
Symbol            sample_ohlc
Strategy          sma_crossover (fast=9 slow=21 size=1)
Period            2026-02-02T14:30:00Z to 2026-03-27T19:45:00Z (1040 bars)

Initial equity    100000.00
Final equity      105627.00
Total return      5.63%
Buy and hold      9.89%
Max drawdown      3.94%
Sharpe ratio      2.69

Closed trades     49
Win rate          51.02%
Profit factor     1.42
Avg trade P&L     96.19
Open position     19 long
Unrealized P&L    913.90
```

The sample prices are [randomly generated](tools/generate_sample_data.py), so this shows what the engine does, not whether the strategy works.

To see the trades on a chart, open `viewer/viewer.html` in a browser and choose `reports/session.json`.

With Visual Studio the program is `build\Release\backtester.exe`. To build on Windows without CMake, run `build.bat`, which uses g++ from MSYS2 or MinGW.

## How it works

```mermaid
flowchart LR
    data[Bars from CSV] --> engine[Backtest loop]
    engine -- bar --> strategy[Strategy]
    strategy -- order --> simulator[Simulator]
    simulator -- fills and equity --> engine
    engine --> metrics[Metrics] --> reports[Reports and viewer]
```

For every bar, in this order:

1. The order placed on the previous bar fills at this bar's open, with slippage and commission.
2. The account is valued at this bar's close.
3. The strategy sees the bar and may place an order for the next one.

A backtest is easy to get subtly wrong, so these are built in:

- **A strategy cannot look ahead.** `ctx.bars()` returns a `std::span` that ends at the current bar, so later prices are out of reach. A test rewrites the second half of the price history and checks that the first half of every strategy's run does not change.
- **The books have to balance.** Equity must always equal the starting cash plus the P&L of every closed trade and of the open position. A test checks this after each of 10,000 random orders, including partial closes, reversals and costs.
- **The Sharpe ratio uses daily returns.** Equity is sampled once a day first, so the ratio means the same thing for 1-minute and daily bars.
- **Bad input is an error.** A malformed row stops the run, and the message gives the file and line. A mistyped option stops it too, as does one the chosen strategy would ignore.

## Strategies

| `--strategy` | Rule |
|---|---|
| `sma_crossover` | Long while a fast moving average is above a slow one, short while it is below. |
| `ctm` | Long while price is above all three of its moving averages, short while it is below all three. Shorts use a slower long-term average. `--ctm-kalman` adds a trend filter on smoothed prices. |
| `orb` | Opening range breakout. The 09:30 bar sets the range, and a close outside it on the next bar opens a trade. The stop is the other side of the range, and the position is closed before 16:00. Times are in New York and follow daylight saving. |
| `one_point_oh` | Trendline breakout. Fits a line to recent highs and another to recent lows, and trades a close through either one. The stop is the recent extreme, and the target is three times as far away. |

`./build/backtester --help` lists every setting.

### Writing your own

```cpp
class BuyTheDip final : public IStrategy {
public:
    void onBar(const Bar& bar, IContext& ctx) override {
        if (ctx.bars().size() < 2) return;
        const double previous_close = ctx.bars()[ctx.barIndex() - 1].close;

        if (ctx.position() == 0 && bar.close < 0.995 * previous_close) {
            ctx.placeOrder(Side::Long, ctx.unitsFor(0.5)); // half of equity
        } else if (bar.close > previous_close) {
            ctx.closePosition();
        }
    }
};
```

Add the file to `CMakeLists.txt`, add the name to the list in `src/options.cpp`, and create the strategy in `createStrategy()` in `src/main.cpp`.

## Data

Any CSV file with a header row works. Columns can be in any order, and `volume` and `symbol` are optional. Times without a UTC offset are read as UTC.

```csv
timestamp,open,high,low,close,volume
2024-01-02T14:30Z,100.0,101.5,99.0,100.5,1000000
```

[Databento](https://databento.com) `ohlcv` CSV files load without changes. When a file has several symbols, each one runs in its own account and the results are compared in a table. Use `--symbol` to pick one:

```bash
./build/backtester --data glbx-mdp3.ohlcv-1m.csv --symbol NQU5 --multiplier 20 --strategy orb --bar 15m
```

`--multiplier` is the value of one point: 20 for NQ futures, 1 for shares. `--databento-dir` reads a folder where each file name is one row of data.

A run writes `report.txt`, `trades.csv`, `equity_curve.csv` and `session.json` to `reports/`.

## Tests

```bash
ctest --test-dir build --build-config Release --output-on-failure
```

This runs the unit tests, then each strategy on the sample data. [CI](https://github.com/W-McPhail/cpp_backtest/actions) builds on Linux, macOS and Windows, and runs the tests under AddressSanitizer and UndefinedBehaviorSanitizer.

## Speed

`./build/benchmark` runs each strategy over a million random 1-minute bars held in memory. On an Apple M3 Pro:

| Strategy | Million bars per second |
|---|---|
| `sma_crossover` | 90 |
| `ctm` | 64 |
| `one_point_oh` | 61 |
| `orb` | 47 |

Reading a million bars from a CSV file takes about 0.3 seconds, so loading takes much longer than the run itself.

## Limitations

- Market orders only. Stops and targets are checked against each bar, but the exit fills at the next bar's open, so a loss can be larger than planned.
- One instrument at a time. Running several symbols means separate accounts, not a portfolio, and they all share one `--multiplier`.
- No margin model. An order is never refused for lack of funds, and the run only stops when equity reaches zero.
- Slippage is a fixed fraction of the price, whatever the volume.
- No parameter search or out-of-sample testing.

## Layout

```
include/ src/      the engine: loading, simulation, run loop, metrics, reports
strategies/        the four strategies
tests/             unit tests, using doctest from third_party/
bench/             speed benchmark
viewer/            browser chart viewer
data/ tools/       sample data and the script that generates it
```
