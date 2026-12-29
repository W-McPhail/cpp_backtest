#include "ctm_strategy_simple.hpp"

#include "context.hpp"
#include "indicators.hpp"

#include <algorithm>
#include <cmath>
#include <optional>

namespace backtest {

namespace {

/// See TrendFilterParams. Directions are +1 for up and -1 for down.
class TrendFilter {
public:
    TrendFilter(const TrendFilterParams& params, int initial_direction)
        : params_(params)
        , direction_(initial_direction)
        , distance_pct_(params.distance_pct_init) {}

    void update(double price) {
        const double smoothed = smooth(price);

        double level = levelFrom(smoothed);
        advanced_ = direction_ * (level - level_) > 0;
        if (advanced_) {
            distance_pct_ =
                std::max(distance_pct_ - params_.distance_pct_decrement, params_.distance_pct_min);
        } else {
            level = level_;
        }

        if (direction_ * (smoothed - level) < 0) {
            direction_ = -direction_;
            distance_pct_ = params_.distance_pct_init;
            level = levelFrom(smoothed);
        }
        level_ = level;
    }

    /// True if the trend points this way and its level advanced on the last bar.
    bool confirms(int direction) const { return advanced_ && direction_ == direction; }

private:
    double levelFrom(double price) const {
        return price * (1.0 - direction_ * distance_pct_ / 100.0);
    }

    double smooth(double price) {
        if (!smoothed_) {
            smoothed_ = price;
            return price;
        }
        const double gain = params_.gain / 10000.0;
        const double error = price - *smoothed_;
        velocity_ += gain * error;
        *smoothed_ += error * std::sqrt(2.0 * gain) + velocity_;
        return *smoothed_;
    }

    TrendFilterParams params_;
    std::optional<double> smoothed_;
    double velocity_{0};
    int direction_;
    double distance_pct_;
    double level_{0};
    bool advanced_{false};
};

/// One direction of the strategy. The short leg is the long leg mirrored, so both are written
/// in terms of `margin`: how far price is on the leg's side of its nearest average.
class CtmLeg {
public:
    CtmLeg(const CtmLegParams& params, Side side)
        : params_(params)
        , side_(side)
        , direction_(side == Side::Long ? 1 : -1)
        , averages_{RollingMean(params.fast), RollingMean(params.medium), RollingMean(params.slow)}
        , filter_(params.filter, direction_) {}

    void update(double price) {
        for (RollingMean& average : averages_)
            average.push(price);
        if (params_.filter.enabled) filter_.update(price);
        if (!ready()) return;

        previous_margin_ = margin_;
        margin_ = std::min({direction_ * (price - averages_[0].value()),
                            direction_ * (price - averages_[1].value()),
                            direction_ * (price - averages_[2].value())});
    }

    bool ready() const {
        return std::all_of(std::begin(averages_), std::end(averages_),
                           [](const RollingMean& average) { return average.ready(); });
    }

    bool wantsEntry() const {
        if (!params_.enabled || !margin_ || *margin_ <= 0) return false;
        if (params_.enter_on_cross_only && !(previous_margin_ && *previous_margin_ <= 0)) {
            return false;
        }
        return !params_.filter.enabled || filter_.confirms(direction_);
    }

    bool wantsExit() const {
        return margin_ && previous_margin_ && *previous_margin_ >= 0 && *margin_ < 0;
    }

    Side side() const { return side_; }

private:
    CtmLegParams params_;
    Side side_;
    int direction_;
    RollingMean averages_[3];
    TrendFilter filter_;
    std::optional<double> margin_;
    std::optional<double> previous_margin_;
};

class CtmStrategy final : public IStrategy {
public:
    explicit CtmStrategy(const CtmParams& params)
        : params_(params)
        , long_(params.long_leg, Side::Long)
        , short_(params.short_leg, Side::Short) {}

    std::size_t warmupBars() const override {
        const CtmLegParams& l = params_.long_leg;
        const CtmLegParams& s = params_.short_leg;
        return static_cast<std::size_t>(
            std::max({l.fast, l.medium, l.slow, s.fast, s.medium, s.slow}));
    }

    void onBar(const Bar& bar, IContext& ctx) override {
        long_.update(bar.close);
        short_.update(bar.close);
        if (!long_.ready() || !short_.ready()) return;

        const double position = ctx.position();
        if (position != 0) {
            const CtmLeg& active = position > 0 ? long_ : short_;
            if (active.wantsExit()) ctx.closePosition();
        } else if (long_.wantsEntry() || short_.wantsEntry()) {
            const CtmLeg& entering = long_.wantsEntry() ? long_ : short_;
            ctx.placeOrder(entering.side(), ctx.unitsFor(params_.position_fraction));
        }
    }

private:
    CtmParams params_;
    CtmLeg long_;
    CtmLeg short_;
};

} // namespace

std::unique_ptr<IStrategy> createCtmStrategy(const CtmParams& params) {
    return std::make_unique<CtmStrategy>(params);
}

} // namespace backtest
