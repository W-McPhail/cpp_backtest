#include "ctm_strategy_simple.hpp"
#include "example_sma_strategy.hpp"
#include "indicators.hpp"
#include "one_point_oh_strategy.hpp"
#include "orb_strategy.hpp"
#include "test_helpers.hpp"

#include <doctest/doctest.h>

using namespace backtest;
using namespace std::chrono_literals;
using doctest::Approx;

namespace {

using Factory = std::function<std::unique_ptr<IStrategy>()>;

CtmParams filteredCtm() {
    CtmParams params;
    params.short_leg.slow = 100;
    params.long_leg.filter.enabled = params.short_leg.filter.enabled = true;
    return params;
}

const std::map<std::string, Factory>& allStrategies() {
    static const std::map<std::string, Factory> factories = {
        {"sma_crossover", [] { return createSmaCrossoverStrategy(); }},
        {"ctm", [] { return createCtmStrategy(); }},
        {"ctm with filter", [] { return createCtmStrategy(filteredCtm()); }},
        {"orb", [] { return createOrbStrategy(); }},
        {"one_point_oh", [] { return createOnePointOhStrategy(); }},
    };
    return factories;
}

} // namespace

TEST_CASE("no strategy can be influenced by future bars") {
    const auto full = randomBars(7, 60);
    const std::size_t cut = full.size() / 2;
    auto altered = full;
    for (std::size_t i = cut; i < altered.size(); ++i) {
        for (double* price :
             {&altered[i].open, &altered[i].high, &altered[i].low, &altered[i].close}) {
            *price *= 1.5;
        }
    }

    for (const auto& [name, create] : allStrategies()) {
        CAPTURE(name);
        const auto original = runBacktest(*create(), full);
        const auto changed = runBacktest(*create(), altered);
        CHECK(original.trades.size() > 0);
        REQUIRE(original.equity_curve.size() >= cut);
        REQUIRE(changed.equity_curve.size() >= cut);
        // Rewriting the second half of the data must leave the first half of the run untouched.
        const auto middle = static_cast<std::ptrdiff_t>(cut);
        CHECK(std::equal(original.equity_curve.begin(), original.equity_curve.begin() + middle,
                         changed.equity_curve.begin()));
    }
}

TEST_CASE("RollingMean averages the last values pushed") {
    RollingMean mean(3);
    mean.push(1);
    mean.push(2);
    CHECK_FALSE(mean.ready());
    mean.push(6);
    CHECK(mean.ready());
    CHECK(mean.value() == Approx(3));
    mean.push(7);
    CHECK(mean.value() == Approx(5));
    CHECK_THROWS(RollingMean(0));
}

TEST_CASE("fitLine finds the least-squares line") {
    const Line exact = fitLine(flatBars({5, 7, 9, 11}), &Bar::close);
    CHECK(exact.slope == Approx(2));
    CHECK(exact.at(3) == Approx(11));

    const Line noisy = fitLine(flatBars({1, 3, 2, 5}), &Bar::high);
    CHECK(noisy.slope == Approx(1.1));
    CHECK(noisy.intercept == Approx(1.1));

    CHECK(fitLine(flatBars({4}), &Bar::close).at(0) == 4);
}

TEST_CASE("sma_crossover follows the trend and turns with it") {
    std::vector<double> prices;
    for (int i = 0; i < 20; ++i)
        prices.push_back(100 + i);
    for (int i = 0; i < 20; ++i)
        prices.push_back(119 - 2 * i);
    const auto strategy = createSmaCrossoverStrategy({.fast = 3, .slow = 6});
    const auto result = runBacktest(*strategy, flatBars(prices));

    REQUIRE(result.trades.size() == 1);
    CHECK(result.trades[0].side == Side::Long);
    CHECK(result.trades[0].pnl > 0);
    CHECK(result.open_position < 0);
}

TEST_CASE("ctm goes long above all averages and exits below any of them") {
    std::vector<double> prices(60, 100);
    for (int i = 1; i <= 20; ++i)
        prices.push_back(100 + i);
    for (int i = 1; i <= 10; ++i)
        prices.push_back(120 - 2 * i);
    CtmParams params;
    params.long_leg = {.fast = 5, .medium = 10, .slow = 20};
    params.short_leg = {.enabled = false, .fast = 5, .medium = 10, .slow = 20};
    const auto result = runBacktest(*createCtmStrategy(params), flatBars(prices));

    REQUIRE(result.trades.size() == 1);
    CHECK(result.trades[0].side == Side::Long);
    CHECK(result.trades[0].entry_price == 102); // signal at 101, filled on the next bar
    CHECK(result.open_position == 0);
}

TEST_CASE("one_point_oh buys a break above falling highs and exits at the target") {
    // Falling highs, then a close above the fitted line. Lowest low is 91.
    std::vector<double> prices = {100, 99, 98, 97, 96, 95, 94, 93, 92, 91, 97};
    const OnePointOhParams params{.lookback = 10, .stop_lookback = 10, .risk_reward = 2};

    SUBCASE("target") {
        // Risk is 97 - 91 = 6, so the target is 109. It is reached at 110 and filled at 111.
        prices.insert(prices.end(), {98, 104, 110, 111});
        const auto result = runBacktest(*createOnePointOhStrategy(params), flatBars(prices));
        REQUIRE(result.trades.size() == 1);
        CHECK(result.trades[0].entry_price == 98);
        CHECK(result.trades[0].exit_price == 111);
    }
    SUBCASE("stop") {
        prices.insert(prices.end(), {98, 95, 91, 90});
        const auto result = runBacktest(*createOnePointOhStrategy(params), flatBars(prices));
        REQUIRE(result.trades.size() == 1);
        CHECK(result.trades[0].exit_price == 90);
    }
}

namespace {

/// 15m bars through one New York session: a 100-102 opening range, a breakout to 103, then flat
/// at `after`.
std::vector<Bar> orbDay(const char* open_utc, double after) {
    std::vector<Bar> bars = {{at(open_utc), 101, 102, 100, 101, 0},
                             makeBar(at(open_utc) + 15min, 101, 103)};
    for (int i = 2; i < 26; ++i)
        bars.push_back(makeBar(at(open_utc) + i * 15min, after, after));
    return bars;
}

} // namespace

TEST_CASE("orb is flat before the session closes, summer and winter") {
    // 09:30 in New York is 13:30 UTC in August and 14:30 UTC in December.
    for (const char* open_utc : {"2025-08-04T13:30", "2025-12-01T14:30"}) {
        CAPTURE(open_utc);
        const auto result = runBacktest(*createOrbStrategy(), orbDay(open_utc, 104));
        REQUIRE(result.trades.size() == 1);
        CHECK(result.trades[0].side == Side::Long);
        CHECK(result.trades[0].entry_time == at(open_utc) + 30min);
        CHECK(result.trades[0].exit_time == at(open_utc) + 25 * 15min); // open of the last bar
        CHECK(result.open_position == 0);
    }
}

TEST_CASE("orb exits when the other side of the range is touched") {
    const auto result = runBacktest(*createOrbStrategy(), orbDay("2025-08-04T13:30", 99));
    REQUIRE(result.trades.size() == 1);
    CHECK(result.trades[0].exit_time == at("2025-08-04T14:15"));
    CHECK(result.trades[0].pnl == Approx(0)); // in and out at 99
}

TEST_CASE("orb can use session times in UTC") {
    OrbParams params;
    params.clock = SessionClock::Utc;
    params.session_open = 13h + 30min;
    params.session_close = 20h;
    CHECK(runBacktest(*createOrbStrategy(params), orbDay("2025-08-04T13:30", 104)).trades.size() ==
          1);
    CHECK(runBacktest(*createOrbStrategy(params), orbDay("2025-12-01T14:30", 104)).trades.empty());
}
