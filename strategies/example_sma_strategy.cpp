#include "example_sma_strategy.hpp"

#include "context.hpp"
#include "indicators.hpp"

#include <algorithm>

namespace backtest {

namespace {

class SmaCrossoverStrategy final : public IStrategy {
public:
    explicit SmaCrossoverStrategy(const SmaParams& params)
        : fast_(params.fast)
        , slow_(params.slow)
        , params_(params) {}

    std::size_t warmupBars() const override {
        return static_cast<std::size_t>(std::max(params_.fast, params_.slow));
    }

    void onBar(const Bar& bar, IContext& ctx) override {
        fast_.push(bar.close);
        slow_.push(bar.close);
        if (!fast_.ready() || !slow_.ready()) return;

        const double spread = fast_.value() - slow_.value();
        const double position = ctx.position();
        if (position == 0) {
            const double units = ctx.unitsFor(params_.position_fraction);
            if (spread > 0) ctx.placeOrder(Side::Long, units);
            if (spread < 0) ctx.placeOrder(Side::Short, units);
        } else if (position * spread < 0) {
            ctx.closePosition();
        }
    }

private:
    RollingMean fast_;
    RollingMean slow_;
    SmaParams params_;
};

} // namespace

std::unique_ptr<IStrategy> createSmaCrossoverStrategy(const SmaParams& params) {
    return std::make_unique<SmaCrossoverStrategy>(params);
}

} // namespace backtest
