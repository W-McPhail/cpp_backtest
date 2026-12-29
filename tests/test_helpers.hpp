#pragma once

#include "backtester.hpp"
#include "context.hpp"

#include <algorithm>
#include <cstdlib>
#include <functional>
#include <map>
#include <random>
#include <string_view>
#include <utility>
#include <vector>

namespace backtest {

inline Timestamp at(std::string_view text) {
    return parseTimestamp(text).value();
}

/// Bar whose range is just wide enough to hold its open and close.
inline Bar makeBar(Timestamp time, double open, double close) {
    return {time, open, std::max(open, close), std::min(open, close), close, 0};
}

/// Bars that open and close at the given prices, `step` apart.
inline std::vector<Bar> flatBars(const std::vector<double>& prices,
                                 std::chrono::minutes step = std::chrono::hours{24}) {
    std::vector<Bar> bars;
    Timestamp time = at("2024-01-01");
    for (const double price : prices) {
        bars.push_back(makeBar(time, price, price));
        time += step;
    }
    return bars;
}

/// Seeded random walk of 15m bars on a 0.25 tick, covering 09:30 to 16:00 New York time.
inline std::vector<Bar> randomBars(unsigned seed, int trading_days) {
    std::mt19937 rng(seed);
    std::uniform_int_distribution<int> tick(-12, 12);
    std::vector<Bar> bars;
    double price = 1000;
    for (int day = 0; day < trading_days; ++day) {
        Timestamp time = at("2024-01-01T14:30") + std::chrono::days{day};
        for (int i = 0; i < 26; ++i, time += std::chrono::minutes{15}) {
            const double open = price;
            const double close = open + 0.25 * tick(rng);
            const double high = std::max(open, close) + 0.25 * std::abs(tick(rng));
            const double low = std::min(open, close) - 0.25 * std::abs(tick(rng));
            bars.push_back({time, open, high, low, close, 100});
            price = close;
        }
    }
    return bars;
}

/// Runs a given action on chosen bars, by index.
class ScriptedStrategy : public IStrategy {
public:
    using Action = std::function<void(IContext&)>;
    explicit ScriptedStrategy(std::map<std::size_t, Action> actions)
        : actions_(std::move(actions)) {}

    void onBar(const Bar& /*bar*/, IContext& ctx) override {
        const auto action = actions_.find(ctx.barIndex());
        if (action != actions_.end()) action->second(ctx);
    }

private:
    std::map<std::size_t, Action> actions_;
};

} // namespace backtest
