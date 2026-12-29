#pragma once

namespace backtest {

/// Direction of a trade. For an order, Long buys and Short sells.
enum class Side { Long, Short };

/// A market order, filled at the next bar's open.
struct Order {
    Side side{Side::Long};
    double quantity{0};
};

} // namespace backtest
