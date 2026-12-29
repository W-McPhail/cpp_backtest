#pragma once

#include "strategy.hpp"

#include <memory>

namespace backtest {

/// Trendline breakout.
///
/// Fits one line to the recent highs and one to the recent lows. Goes long when the close crosses
/// above a falling line of highs, short when it crosses below a rising line of lows. The stop is
/// the lowest low (or highest high) before the breakout, and the target is `risk_reward` times
/// as far away as the stop.
///
/// Stop and target are checked against each bar's range, but the exit is a market order that
/// fills at the next open, so the realised loss can be larger than the distance to the stop.
struct OnePointOhParams {
    int lookback = 20;               // bars in each fitted line
    int stop_lookback = 20;          // bars searched for the stop level
    double position_fraction = 0.15; // of equity
    double risk_reward = 3.0;
};

std::unique_ptr<IStrategy> createOnePointOhStrategy(const OnePointOhParams& params = {});

} // namespace backtest
