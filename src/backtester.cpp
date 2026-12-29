#include "backtester.hpp"

#include "context.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace backtest {

namespace {

class BacktestContext final : public IContext {
public:
    BacktestContext(Simulator& simulator, double multiplier)
        : simulator_(simulator)
        , multiplier_(multiplier) {}

    void setVisibleBars(std::span<const Bar> bars) { visible_ = bars; }

    void placeOrder(Side side, double quantity) override { simulator_.placeOrder(side, quantity); }
    double position() const override { return simulator_.position(); }
    double equity() const override { return simulator_.equity(); }
    double cash() const override { return simulator_.cash(); }
    std::span<const Bar> bars() const override { return visible_; }

    double unitsFor(double equity_fraction) const override {
        const double unit_value = lastClose() * multiplier_;
        if (unit_value <= 0) return 0;
        return std::max(1.0, std::floor(equity() * equity_fraction / unit_value));
    }

private:
    Simulator& simulator_;
    double multiplier_;
    std::span<const Bar> visible_;
};

} // namespace

BacktestResult runBacktest(IStrategy& strategy, std::span<const Bar> bars,
                           const SimulatorConfig& config) {
    Simulator simulator(config);
    BacktestContext context(simulator, config.multiplier);
    std::string stop_reason;

    strategy.onStart(context);
    for (std::size_t i = 0; i < bars.size(); ++i) {
        const Bar& bar = bars[i];
        simulator.processOrders(bar);
        simulator.updateEquity(bar);
        if (simulator.equity() <= 0) {
            stop_reason = "account equity reached zero on " + formatTimestamp(bar.timestamp);
            break;
        }
        context.setVisibleBars(bars.first(i + 1));
        strategy.onBar(bar, context);
    }
    strategy.onEnd(context);

    BacktestResult result;
    result.initial_cash = config.initial_cash;
    result.final_equity = simulator.equity();
    result.open_position = simulator.position();
    result.unrealized_pnl = simulator.unrealizedPnl();
    result.trades = simulator.trades();
    result.equity_curve = simulator.equityCurve();
    result.stop_reason = std::move(stop_reason);
    return result;
}

} // namespace backtest
