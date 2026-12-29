#include "report.hpp"

#include "test_helpers.hpp"

#include <doctest/doctest.h>
#include <sstream>

using namespace backtest;

namespace {

/// Buys one unit on the second of three bars and sells it on the third.
struct Example {
    std::vector<Bar> bars = flatBars({1.08535, 1.08535, 1.09});
    BacktestResult result;
    Example() {
        ScriptedStrategy strategy({{0, [](IContext& ctx) { ctx.placeOrder(Side::Long, 100); }},
                                   {1, [](IContext& ctx) { ctx.closePosition(); }}});
        result = runBacktest(strategy, bars, {.initial_cash = 1'000});
    }
};

} // namespace

TEST_CASE("the trade log keeps full price precision") {
    const Example example;
    std::ostringstream out;
    Report({"EURUSD", "test", ""}, example.bars, example.result).writeTrades(out);
    CHECK(out.str() ==
          "entry_time,exit_time,side,quantity,entry_price,exit_price,pnl,pnl_pct\n"
          "2024-01-02T00:00:00Z,2024-01-03T00:00:00Z,long,100,1.08535,1.09,0.47,0.43\n");
}

TEST_CASE("the equity curve has one row per bar") {
    const Example example;
    std::ostringstream out;
    Report({"EURUSD", "test", ""}, example.bars, example.result).writeEquityCurve(out);
    CHECK(out.str() ==
          "timestamp,equity\n"
          "2024-01-01T00:00:00Z,1000.00\n"
          "2024-01-02T00:00:00Z,1000.00\n"
          "2024-01-03T00:00:00Z,1000.47\n");
}

TEST_CASE("the session file escapes text and holds bars, trades and equity") {
    const Example example;
    std::ostringstream out;
    Report({"a\"b\\c", "test", "x=1"}, example.bars, example.result).writeSession(out);
    const std::string json = out.str();
    const auto contains = [&](const char* part) { return json.find(part) != std::string::npos; };
    CHECK(contains(R"("symbol": "a\"b\\c")"));
    CHECK(contains(R"({"t":"2024-01-01T00:00:00Z","o":1.08535,)"));
    CHECK(contains(R"("side":"long","quantity":100,"entry_price":1.08535)"));
    CHECK(contains(R"("equity": [1000.00,1000.00,1000.47])"));
}

TEST_CASE("the summary mentions an early stop and an open position") {
    ScriptedStrategy strategy({{0, [](IContext& ctx) { ctx.placeOrder(Side::Short, 3); }}});
    const auto bars = flatBars({100, 100, 1'000});
    const auto result = runBacktest(strategy, bars, {.initial_cash = 1'000});
    std::ostringstream out;
    Report({"X", "test", ""}, bars, result).writeSummary(out);
    CHECK(out.str().find("equity reached zero on 2024-01-03") != std::string::npos);
    CHECK(out.str().find("3 short") != std::string::npos);
}
