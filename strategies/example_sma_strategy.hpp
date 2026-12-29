#pragma once

#include "strategy.hpp"

#include <memory>

namespace backtest {

/// Moving-average crossover: long while the fast average is above the slow one, short while it
/// is below. When the averages cross, the position is closed on the next bar and the opposite
/// one is opened on the bar after.
struct SmaParams {
    int fast = 9;
    int slow = 21;
    double position_fraction = 1.0; // of equity
};

std::unique_ptr<IStrategy> createSmaCrossoverStrategy(const SmaParams& params = {});

} // namespace backtest
