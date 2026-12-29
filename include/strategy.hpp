#pragma once

#include "bar.hpp"

#include <cstddef>

namespace backtest {

class IContext;

/// Interface a trading algorithm implements.
/// Strategies keep state between bars, so use a new instance for each run.
class IStrategy {
public:
    virtual ~IStrategy() = default;

    /// Called once per bar in time order, after the bar has closed.
    /// Orders placed here fill at the next bar's open.
    virtual void onBar(const Bar& bar, IContext& ctx) = 0;

    /// Bars the strategy needs before it can trade.
    virtual std::size_t warmupBars() const { return 0; }

    /// Optional: called before the first bar, when ctx.bars() is still empty.
    virtual void onStart(IContext& /*ctx*/) {}

    /// Optional: called after the last bar. Orders placed here never fill.
    virtual void onEnd(IContext& /*ctx*/) {}
};

} // namespace backtest
