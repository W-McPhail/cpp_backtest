#pragma once

#include "backtester.hpp"

#include <span>

namespace backtest {

struct BacktestMetrics {
    double total_return_pct{0};
    double buy_hold_return_pct{0}; // buying the first open and holding to the last close
    double max_drawdown_pct{0};    // largest fall from a peak in equity
    double sharpe_ratio{0};        // see sharpeRatio()
    int num_trades{0};             // closed trades only
    int winning_trades{0};
    double win_rate_pct{0};
    double avg_trade_pnl{0};
    double profit_factor{0}; // gross profit / gross loss; infinite if nothing was lost
};

BacktestMetrics computeMetrics(const BacktestResult& result, std::span<const Bar> bars);

/// Largest peak-to-trough fall in equity, in percent. The initial cash counts as the first peak.
double maxDrawdownPct(double initial_cash, std::span<const double> equity_curve);

/// Annualised Sharpe ratio (risk-free rate of zero) from daily returns, scaled by sqrt(252).
///
/// Equity is sampled at the last bar of each UTC day first. That way the ratio means the same
/// thing whether the run used 1-minute or daily bars. Returns 0 with fewer than two days.
double sharpeRatio(double initial_cash, std::span<const double> equity_curve,
                   std::span<const Bar> bars);

} // namespace backtest
