#pragma once

#include "bar.hpp"
#include "simulator.hpp"
#include "strategy.hpp"

#include <span>
#include <string>
#include <vector>

namespace backtest {

/// Everything a run produced. Metrics and reports are computed from this.
struct BacktestResult {
    double initial_cash{0};
    double final_equity{0};
    double open_position{0};  // signed units still held after the last bar
    double unrealized_pnl{0}; // on that position, net of its entry commission
    std::vector<Trade> trades;
    std::vector<double> equity_curve; // one point per bar processed, marked at the close
    std::string stop_reason;          // empty if the run reached the last bar
};

/// Run `strategy` over `bars`, which must be sorted by time.
///
/// For each bar, in order:
///   1. the order placed on the previous bar fills at this bar's open
///   2. the account is marked at this bar's close
///   3. the strategy sees the bar and may place an order for the next one
///
/// The run stops early if equity falls to zero or below.
BacktestResult runBacktest(IStrategy& strategy, std::span<const Bar> bars,
                           const SimulatorConfig& config = {});

} // namespace backtest
