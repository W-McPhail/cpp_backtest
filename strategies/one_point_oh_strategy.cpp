#include "one_point_oh_strategy.hpp"

#include "context.hpp"
#include "indicators.hpp"

#include <algorithm>

namespace backtest {

namespace {

class OnePointOhStrategy final : public IStrategy {
public:
    explicit OnePointOhStrategy(const OnePointOhParams& params)
        : params_(params)
        , lookback_(static_cast<std::size_t>(params.lookback))
        , stop_lookback_(static_cast<std::size_t>(params.stop_lookback)) {}

    std::size_t warmupBars() const override { return lookback_ + 1; }

    void onBar(const Bar& bar, IContext& ctx) override {
        if (ctx.position() != 0) {
            if (stopOrTargetHit(bar, ctx.position() > 0)) ctx.closePosition();
            return;
        }

        const std::span<const Bar> bars = ctx.bars();
        if (bars.size() < warmupBars()) return;

        const Line highs = fitLine(bars.last(lookback_), &Bar::high);
        const Line lows = fitLine(bars.last(lookback_), &Bar::low);
        const double x = static_cast<double>(lookback_) - 1; // current bar's place on the lines
        const double previous_close = bars[bars.size() - 2].close;

        const bool broke_above =
            highs.slope < 0 && previous_close <= highs.at(x - 1) && bar.close > highs.at(x);
        const bool broke_below =
            lows.slope > 0 && previous_close >= lows.at(x - 1) && bar.close < lows.at(x);
        if (!broke_above && !broke_below) return;

        const std::span<const Bar> earlier = bars.first(bars.size() - 1);
        const std::span<const Bar> recent = earlier.last(std::min(stop_lookback_, earlier.size()));
        if (broke_above) {
            const double stop = std::min_element(recent.begin(), recent.end(), lowerLow)->low;
            if (stop < bar.close) enter(Side::Long, bar.close, stop, ctx);
        } else {
            const double stop = std::max_element(recent.begin(), recent.end(), lowerHigh)->high;
            if (stop > bar.close) enter(Side::Short, bar.close, stop, ctx);
        }
    }

private:
    static bool lowerLow(const Bar& a, const Bar& b) { return a.low < b.low; }
    static bool lowerHigh(const Bar& a, const Bar& b) { return a.high < b.high; }

    bool stopOrTargetHit(const Bar& bar, bool is_long) const {
        return is_long ? bar.low <= stop_ || bar.high >= target_
                       : bar.high >= stop_ || bar.low <= target_;
    }

    void enter(Side side, double price, double stop, IContext& ctx) {
        ctx.placeOrder(side, ctx.unitsFor(params_.position_fraction));
        stop_ = stop;
        target_ = price + params_.risk_reward * (price - stop); // below price for a short
    }

    OnePointOhParams params_;
    std::size_t lookback_;
    std::size_t stop_lookback_;
    double stop_{0};
    double target_{0};
};

} // namespace

std::unique_ptr<IStrategy> createOnePointOhStrategy(const OnePointOhParams& params) {
    return std::make_unique<OnePointOhStrategy>(params);
}

} // namespace backtest
