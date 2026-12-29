#include "metrics.hpp"

#include "test_helpers.hpp"

#include <doctest/doctest.h>
#include <cmath>
#include <limits>

using namespace backtest;
using doctest::Approx;

TEST_CASE("maxDrawdownPct is the largest fall from a running peak") {
    CHECK(maxDrawdownPct(100, std::vector<double>{110, 120, 90, 130, 117}) == Approx(25));
    CHECK(maxDrawdownPct(100, std::vector<double>{80, 90}) == Approx(20)); // initial cash is a peak
    CHECK(maxDrawdownPct(100, std::vector<double>{101, 102}) == 0);
    CHECK(maxDrawdownPct(100, {}) == 0);
}

TEST_CASE("sharpeRatio matches a hand calculation") {
    const auto bars = flatBars({1, 1, 1});
    // Daily returns of +1%, -1%, +3%: mean 1%, sample standard deviation 2%.
    const std::vector<double> equity = {101, 99.99, 102.9897};
    CHECK(sharpeRatio(100, equity, bars) == Approx(0.5 * std::sqrt(252)));
}

TEST_CASE("sharpeRatio does not depend on the bar size") {
    const std::vector<double> daily_equity = {101, 100, 103, 102, 105};
    const auto daily_bars = flatBars({1, 1, 1, 1, 1});

    // The same account sampled 24 times a day. It ends each day at the same value.
    std::vector<Bar> hourly_bars;
    std::vector<double> hourly_equity;
    for (std::size_t day = 0; day < daily_equity.size(); ++day) {
        for (int hour = 0; hour < 24; ++hour) {
            const Timestamp time = daily_bars[day].timestamp + std::chrono::hours{hour};
            hourly_bars.push_back(makeBar(time, 1, 1));
            hourly_equity.push_back(hour == 23 ? daily_equity[day] : 90 + hour);
        }
    }
    CHECK(sharpeRatio(100, hourly_equity, hourly_bars) ==
          Approx(sharpeRatio(100, daily_equity, daily_bars)));
}

TEST_CASE("sharpeRatio is zero when it cannot be computed") {
    CHECK(sharpeRatio(100, {}, {}) == 0);
    CHECK(sharpeRatio(100, std::vector<double>{110}, flatBars({1})) == 0);
    CHECK(sharpeRatio(100, std::vector<double>{100, 100}, flatBars({1, 1})) == 0);
}

TEST_CASE("computeMetrics summarises trades") {
    BacktestResult result;
    result.initial_cash = 100;
    result.final_equity = 130;
    for (const double pnl : {40.0, -10.0, 20.0, -20.0}) {
        Trade trade;
        trade.pnl = pnl;
        result.trades.push_back(trade);
    }
    const auto metrics = computeMetrics(result, flatBars({10, 12}));
    CHECK(metrics.total_return_pct == Approx(30));
    CHECK(metrics.buy_hold_return_pct == Approx(20));
    CHECK(metrics.num_trades == 4);
    CHECK(metrics.winning_trades == 2);
    CHECK(metrics.win_rate_pct == Approx(50));
    CHECK(metrics.avg_trade_pnl == Approx(7.5));
    CHECK(metrics.profit_factor == Approx(2));

    result.trades.resize(1);
    CHECK(computeMetrics(result, {}).profit_factor == std::numeric_limits<double>::infinity());
}
