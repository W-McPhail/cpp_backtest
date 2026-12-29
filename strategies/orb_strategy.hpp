#pragma once

#include "strategy.hpp"

#include <chrono>
#include <memory>

namespace backtest {

/// Clock that session times are written in. Bars themselves are always stored in UTC.
enum class SessionClock { UsEastern, Utc };

/// Opening range breakout.
///
/// The bar starting at `session_open` sets the range. If the next bar closes above its high the
/// strategy goes long with a stop at its low, and the reverse for shorts. At most one trade a
/// day, flat by `session_close`. Needs a bar that starts exactly at the session open, so 15m
/// bars work for a 09:30 open but 1h bars do not.
struct OrbParams {
    double position_fraction = 0.15; // of equity
    std::chrono::minutes session_open{9 * 60 + 30};
    std::chrono::minutes session_close{16 * 60};
    SessionClock clock = SessionClock::UsEastern;
};

std::unique_ptr<IStrategy> createOrbStrategy(const OrbParams& params = {});

} // namespace backtest
