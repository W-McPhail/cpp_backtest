#pragma once

#include "bar.hpp"
#include "order.hpp"

#include <cstddef>
#include <span>

namespace backtest {

/// What a strategy can see and do while a bar is being processed.
class IContext {
public:
    virtual ~IContext() = default;

    /// Place a market order, filled at the next bar's open.
    /// Only one order can be pending: a second call on the same bar replaces the first.
    virtual void placeOrder(Side side, double quantity) = 0;

    /// Signed position: positive = long, negative = short, 0 = flat.
    virtual double position() const = 0;

    /// Cash plus the open position, marked at the current bar's close.
    virtual double equity() const = 0;

    /// Cash, excluding the value of the open position.
    virtual double cash() const = 0;

    /// Whole units whose value at the current close is `equity_fraction` of equity.
    /// Rounds down, but never below one unit, so a small account may end up using leverage.
    /// Returns 0 when the price is not positive (possible for calendar spreads).
    virtual double unitsFor(double equity_fraction) const = 0;

    /// Bars up to and including the current one. Later bars cannot be reached from here,
    /// so a strategy cannot look ahead even by accident.
    virtual std::span<const Bar> bars() const = 0;

    /// 0-based index of the current bar.
    std::size_t barIndex() const { return bars().size() - 1; }

    /// Close of the current bar.
    double lastClose() const { return bars().back().close; }

    /// Flatten the position at the next bar's open. Does nothing when already flat.
    void closePosition() {
        const double held = position();
        if (held > 0) placeOrder(Side::Short, held);
        if (held < 0) placeOrder(Side::Long, -held);
    }
};

} // namespace backtest
