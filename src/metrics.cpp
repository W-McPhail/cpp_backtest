#include "metrics.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>

namespace backtest {

namespace {

constexpr double kTradingDaysPerYear = 252.0;

std::vector<double> dailyReturns(double initial_cash, std::span<const double> equity_curve,
                                 std::span<const Bar> bars) {
    std::vector<double> returns;
    double previous = initial_cash;
    for (std::size_t i = 0; i < equity_curve.size(); ++i) {
        using std::chrono::days;
        const bool last_of_day =
            i + 1 == equity_curve.size() || std::chrono::floor<days>(bars[i].timestamp) !=
                                                std::chrono::floor<days>(bars[i + 1].timestamp);
        if (!last_of_day) continue;
        returns.push_back(equity_curve[i] / previous - 1.0);
        previous = equity_curve[i];
    }
    return returns;
}

} // namespace

double maxDrawdownPct(double initial_cash, std::span<const double> equity_curve) {
    double peak = initial_cash;
    double worst = 0;
    for (const double equity : equity_curve) {
        peak = std::max(peak, equity);
        worst = std::max(worst, (peak - equity) / peak);
    }
    return 100.0 * worst;
}

double sharpeRatio(double initial_cash, std::span<const double> equity_curve,
                   std::span<const Bar> bars) {
    const std::vector<double> returns = dailyReturns(initial_cash, equity_curve, bars);
    if (returns.size() < 2) return 0;

    const auto n = static_cast<double>(returns.size());
    const double mean = std::accumulate(returns.begin(), returns.end(), 0.0) / n;
    double squared_deviations = 0;
    for (const double r : returns)
        squared_deviations += (r - mean) * (r - mean);
    const double deviation = std::sqrt(squared_deviations / (n - 1));
    return deviation > 0 ? mean / deviation * std::sqrt(kTradingDaysPerYear) : 0;
}

BacktestMetrics computeMetrics(const BacktestResult& result, std::span<const Bar> bars) {
    BacktestMetrics metrics;
    metrics.total_return_pct = 100.0 * (result.final_equity / result.initial_cash - 1.0);
    if (!bars.empty() && bars.front().open > 0) {
        metrics.buy_hold_return_pct = 100.0 * (bars.back().close / bars.front().open - 1.0);
    }
    metrics.max_drawdown_pct = maxDrawdownPct(result.initial_cash, result.equity_curve);
    metrics.sharpe_ratio = sharpeRatio(result.initial_cash, result.equity_curve, bars);

    double gross_profit = 0;
    double gross_loss = 0;
    for (const Trade& trade : result.trades) {
        if (trade.pnl > 0) {
            ++metrics.winning_trades;
            gross_profit += trade.pnl;
        } else {
            gross_loss -= trade.pnl;
        }
    }
    metrics.num_trades = static_cast<int>(result.trades.size());
    if (metrics.num_trades > 0) {
        metrics.win_rate_pct = 100.0 * metrics.winning_trades / metrics.num_trades;
        metrics.avg_trade_pnl = (gross_profit - gross_loss) / metrics.num_trades;
        metrics.profit_factor =
            gross_loss > 0 ? gross_profit / gross_loss : std::numeric_limits<double>::infinity();
    }
    return metrics;
}

} // namespace backtest
