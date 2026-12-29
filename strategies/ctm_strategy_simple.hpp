#pragma once

#include "strategy.hpp"

#include <memory>

namespace backtest {

/// Trailing-level trend filter on smoothed prices.
///
/// Prices go through a Kalman smoother with a fixed gain (an alpha-beta filter: the gain is a
/// setting, not estimated from noise covariances). A level then trails the smoothed price,
/// moving only in the direction of the trend, and the trend flips when price crosses it.
struct TrendFilterParams {
    bool enabled = false;
    double gain = 2400.0;           // out of 10000
    double distance_pct_init = 0.7; // distance of the level right after a flip
    double distance_pct_min = 1.2;  // lower bound once the level has moved
    double distance_pct_decrement = 0.001;
};

/// One direction of the strategy.
struct CtmLegParams {
    bool enabled = true;
    int fast = 22;
    int medium = 22;
    int slow = 70;
    bool enter_on_cross_only = false;
    TrendFilterParams filter{};
};

/// CTM 2.0: trade in the direction of price relative to three moving averages.
///
/// Long when price is above all three, until it falls below any of them. Short when price is
/// below all three, until it rises above any. The short side uses a slower average, so it only
/// trades against a long-term downtrend. With the filter on, entries also need the trend to
/// agree and the trailing level to have advanced on that bar.
struct CtmParams {
    CtmLegParams long_leg;
    CtmLegParams short_leg{.slow = 333};
    double position_fraction = 1.0; // of equity
};

std::unique_ptr<IStrategy> createCtmStrategy(const CtmParams& params = {});

} // namespace backtest
