#include "backtester.hpp"

#include "test_helpers.hpp"

#include <doctest/doctest.h>

using namespace backtest;
using doctest::Approx;

TEST_CASE("an order fills at the next bar's open") {
    const std::vector<Bar> bars = {makeBar(at("2024-01-01"), 100, 105),
                                   makeBar(at("2024-01-02"), 110, 115),
                                   makeBar(at("2024-01-03"), 120, 125)};
    ScriptedStrategy strategy({{0, [](IContext& ctx) { ctx.placeOrder(Side::Long, 1); }},
                               {1, [](IContext& ctx) { ctx.closePosition(); }}});

    const BacktestResult result = runBacktest(strategy, bars);
    REQUIRE(result.trades.size() == 1);
    CHECK(result.trades[0].entry_price == 110);
    CHECK(result.trades[0].entry_time == at("2024-01-02"));
    CHECK(result.trades[0].exit_price == 120);
    CHECK(result.trades[0].exit_time == at("2024-01-03"));
    CHECK(result.final_equity == Approx(100'010));
}

TEST_CASE("a strategy sees nothing past the current bar") {
    struct Watcher : IStrategy {
        std::size_t calls = 0;
        void onBar(const Bar& bar, IContext& ctx) override {
            ++calls;
            CHECK(ctx.bars().size() == calls);
            CHECK(&ctx.bars().back() == &bar);
            CHECK(ctx.barIndex() == calls - 1);
            CHECK(ctx.lastClose() == bar.close);
        }
    } watcher;
    runBacktest(watcher, flatBars({10, 11, 12, 13}));
    CHECK(watcher.calls == 4);
}

TEST_CASE("equity is marked at the current close before the strategy runs") {
    const auto bars = flatBars({100, 100, 150});
    double seen = 0;
    ScriptedStrategy strategy({{0, [](IContext& ctx) { ctx.placeOrder(Side::Long, 10); }},
                               {2, [&](IContext& ctx) { seen = ctx.equity(); }}});
    runBacktest(strategy, bars, {.initial_cash = 1'000});
    CHECK(seen == Approx(1'500));
}

TEST_CASE("unitsFor rounds down to whole units, never below one") {
    std::vector<double> units;
    const auto record = [&](IContext& ctx) {
        units = {ctx.unitsFor(0.5), ctx.unitsFor(0.29), ctx.unitsFor(0.01)};
    };
    ScriptedStrategy strategy({{0, record}});

    runBacktest(strategy, flatBars({100}), {.initial_cash = 1'000});
    CHECK(units == std::vector<double>{5, 2, 1});

    // One NQ contract at 20 per point is worth far more than this account.
    runBacktest(strategy, flatBars({20'000}), {.initial_cash = 100'000, .multiplier = 20});
    CHECK(units == std::vector<double>{1, 1, 1});

    runBacktest(strategy, flatBars({-5}));
    CHECK(units == std::vector<double>{0, 0, 0});
}

TEST_CASE("the run stops when the account is wiped out") {
    ScriptedStrategy strategy({{0, [](IContext& ctx) { ctx.placeOrder(Side::Long, 100); }}});
    const auto bars = flatBars({100, 100, 95, 90, 85, 80});
    const BacktestResult result = runBacktest(strategy, bars, {.initial_cash = 1'000});

    CHECK(result.final_equity == Approx(0));
    CHECK(result.equity_curve.size() == 4);
    CHECK(result.stop_reason.find("2024-01-04") != std::string::npos);
}

TEST_CASE("an order on the last bar never fills, and open positions are reported") {
    ScriptedStrategy strategy({{0, [](IContext& ctx) { ctx.placeOrder(Side::Short, 2); }},
                               {2, [](IContext& ctx) { ctx.closePosition(); }}});
    const BacktestResult result = runBacktest(strategy, flatBars({100, 100, 90}));
    CHECK(result.trades.empty());
    CHECK(result.open_position == -2);
    CHECK(result.unrealized_pnl == Approx(20));
    CHECK(result.final_equity == Approx(100'020));
}

TEST_CASE("running on no data changes nothing") {
    ScriptedStrategy strategy({});
    const BacktestResult result = runBacktest(strategy, {});
    CHECK(result.final_equity == 100'000);
    CHECK(result.equity_curve.empty());
}
