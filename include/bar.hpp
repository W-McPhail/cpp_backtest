#pragma once

#include "timestamp.hpp"

namespace backtest {

/// One OHLCV bar. `timestamp` is the start of the bar's interval.
struct Bar {
    Timestamp timestamp{};
    double open{0};
    double high{0};
    double low{0};
    double close{0};
    double volume{0};
};

} // namespace backtest
