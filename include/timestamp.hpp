#pragma once

#include <chrono>
#include <optional>
#include <string>
#include <string_view>

namespace backtest {

/// Every time in the engine is UTC, to the second.
using Timestamp = std::chrono::sys_seconds;

/// Parse an ISO 8601 date or date-time ("2024-01-02", "2024-01-02T09:30",
/// "2024-01-02 09:30:00-05:00") or integer nanoseconds since the Unix epoch.
/// A time without an offset is taken as UTC. Returns nullopt if the text is not a valid time.
std::optional<Timestamp> parseTimestamp(std::string_view text);

/// Format as "2024-01-02T09:30:00Z".
std::string formatTimestamp(Timestamp time);

/// Wall-clock time in New York, following the daylight saving rules in force since 2007.
std::chrono::local_seconds toUsEastern(Timestamp time);

} // namespace backtest
