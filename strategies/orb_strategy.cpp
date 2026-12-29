#include "orb_strategy.hpp"

#include "context.hpp"

#include <algorithm>

namespace backtest {

namespace {

class OrbStrategy final : public IStrategy {
public:
    explicit OrbStrategy(const OrbParams& params)
        : params_(params) {}

    std::size_t warmupBars() const override { return 2; }

    void onBar(const Bar& bar, IContext& ctx) override {
        using std::chrono::days;
        using std::chrono::floor;

        const std::chrono::local_seconds now = sessionTime(bar.timestamp);
        const std::chrono::local_days today = floor<days>(now);
        const std::chrono::seconds time_of_day = now - today;

        if (ctx.barIndex() > 0) {
            bar_length_ = std::min(bar_length_, bar.timestamp - previous_bar_);
        }
        previous_bar_ = bar.timestamp;

        if (today != today_) {
            today_ = today;
            phase_ = Phase::WaitingForOpen;
            ctx.closePosition(); // still open only if data was missing around yesterday's close
        }

        switch (phase_) {
        case Phase::WaitingForOpen:
            if (time_of_day == params_.session_open) {
                range_high_ = bar.high;
                range_low_ = bar.low;
                phase_ = Phase::WaitingForBreakout;
            }
            break;

        case Phase::WaitingForBreakout:
            if (bar.close > range_high_) {
                ctx.placeOrder(Side::Long, ctx.unitsFor(params_.position_fraction));
                stop_ = range_low_;
            } else if (bar.close < range_low_) {
                ctx.placeOrder(Side::Short, ctx.unitsFor(params_.position_fraction));
                stop_ = range_high_;
            }
            phase_ = Phase::Managing;
            break;

        case Phase::Managing: {
            const double position = ctx.position();
            const bool stopped =
                (position > 0 && bar.low <= stop_) || (position < 0 && bar.high >= stop_);
            // Orders fill at the next bar's open, so to be flat by the close the exit has to go
            // in while there is still one bar left in the session.
            const bool session_ending = time_of_day + 2 * bar_length_ >= params_.session_close;
            if (stopped || session_ending) ctx.closePosition();
            break;
        }
        }
    }

private:
    enum class Phase { WaitingForOpen, WaitingForBreakout, Managing };

    std::chrono::local_seconds sessionTime(Timestamp time) const {
        if (params_.clock == SessionClock::UsEastern) return toUsEastern(time);
        return std::chrono::local_seconds{time.time_since_epoch()};
    }

    OrbParams params_;
    Phase phase_{Phase::WaitingForOpen};
    std::chrono::local_days today_{};
    double range_high_{0};
    double range_low_{0};
    double stop_{0};

    // Shortest gap between bars so far. The data may be any resolution, and may have holes.
    std::chrono::seconds bar_length_{std::chrono::hours{24}};
    Timestamp previous_bar_{};
};

} // namespace

std::unique_ptr<IStrategy> createOrbStrategy(const OrbParams& params) {
    return std::make_unique<OrbStrategy>(params);
}

} // namespace backtest
