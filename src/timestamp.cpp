#include "timestamp.hpp"

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <cstdio>

namespace backtest {

namespace {

bool isDigit(char c) {
    return c >= '0' && c <= '9';
}

/// Consume exactly `count` digits from the front of `text`.
std::optional<int> takeDigits(std::string_view& text, std::size_t count) {
    if (text.size() < count) return std::nullopt;
    int value = 0;
    for (const char c : text.substr(0, count)) {
        if (!isDigit(c)) return std::nullopt;
        value = value * 10 + (c - '0');
    }
    text.remove_prefix(count);
    return value;
}

/// Consume one character if it is in `allowed`.
bool takeChar(std::string_view& text, std::string_view allowed) {
    if (text.empty() || allowed.find(text.front()) == std::string_view::npos) return false;
    text.remove_prefix(1);
    return true;
}

std::optional<Timestamp> takeDate(std::string_view& text) {
    using namespace std::chrono;
    const auto y = takeDigits(text, 4);
    if (!y || !takeChar(text, "-")) return std::nullopt;
    const auto m = takeDigits(text, 2);
    if (!m || !takeChar(text, "-")) return std::nullopt;
    const auto d = takeDigits(text, 2);
    if (!d) return std::nullopt;

    const year_month_day date{year{*y}, month{static_cast<unsigned>(*m)},
                              day{static_cast<unsigned>(*d)}};
    if (!date.ok()) return std::nullopt;
    return sys_days{date};
}

/// Time of day as HH:MM[:SS[.fraction]]. '_' may stand in for ':' because Windows file names
/// cannot contain colons (see loadDatabentoDir).
std::optional<std::chrono::seconds> takeTimeOfDay(std::string_view& text) {
    const auto h = takeDigits(text, 2);
    if (!h || *h > 23 || !takeChar(text, ":_")) return std::nullopt;
    const auto m = takeDigits(text, 2);
    if (!m || *m > 59) return std::nullopt;

    int s = 0;
    if (takeChar(text, ":_")) {
        const auto parsed = takeDigits(text, 2);
        if (!parsed || *parsed > 59) return std::nullopt;
        s = *parsed;
        if (takeChar(text, ".")) {
            text.remove_prefix(std::min(text.find_first_not_of("0123456789"), text.size()));
        }
    }
    return std::chrono::hours{*h} + std::chrono::minutes{*m} + std::chrono::seconds{s};
}

/// UTC offset: nothing, "Z", "+HH:MM", "+HHMM" or "+HH".
std::optional<std::chrono::seconds> takeOffset(std::string_view& text) {
    using std::chrono::seconds;
    if (text.empty() || takeChar(text, "Z")) return seconds{0};

    const int sign = text.front() == '-' ? -1 : 1;
    if (!takeChar(text, "+-")) return std::nullopt;
    const auto h = takeDigits(text, 2);
    if (!h || *h > 23) return std::nullopt;
    takeChar(text, ":_");
    const auto m = text.empty() ? std::optional<int>{0} : takeDigits(text, 2);
    if (!m || *m > 59) return std::nullopt;
    return sign * seconds{std::chrono::hours{*h} + std::chrono::minutes{*m}};
}

} // namespace

std::optional<Timestamp> parseTimestamp(std::string_view text) {
    using namespace std::chrono;

    // Epoch times in seconds, milliseconds or microseconds have at most 16 digits today. They are
    // rejected below, not misread as nanoseconds.
    if (text.size() > 16 && std::all_of(text.begin(), text.end(), isDigit)) {
        std::int64_t count = 0;
        const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), count);
        if (error != std::errc{}) return std::nullopt;
        return Timestamp{duration_cast<seconds>(nanoseconds{count})};
    }

    const auto date = takeDate(text);
    if (!date || text.empty()) return date;

    if (!takeChar(text, "T ")) return std::nullopt;
    const auto time_of_day = takeTimeOfDay(text);
    if (!time_of_day) return std::nullopt;
    const auto offset = takeOffset(text);
    if (!offset || !text.empty()) return std::nullopt;
    return *date + *time_of_day - *offset;
}

std::string formatTimestamp(Timestamp time) {
    using namespace std::chrono;
    const auto midnight = floor<days>(time);
    const year_month_day date{midnight};
    const hh_mm_ss clock{time - midnight};

    char buffer[40];
    std::snprintf(buffer, sizeof(buffer), "%04d-%02u-%02uT%02d:%02d:%02dZ",
                  static_cast<int>(date.year()), static_cast<unsigned>(date.month()),
                  static_cast<unsigned>(date.day()), static_cast<int>(clock.hours().count()),
                  static_cast<int>(clock.minutes().count()),
                  static_cast<int>(clock.seconds().count()));
    return buffer;
}

std::chrono::local_seconds toUsEastern(Timestamp time) {
    using namespace std::chrono;
    // Clocks change at 02:00 local: 07:00 UTC in March (from EST), 06:00 UTC in November (from
    // EDT).
    const year y = year_month_day{floor<days>(time)}.year();
    const Timestamp dst_start = sys_days{y / March / Sunday[2]} + hours{7};
    const Timestamp dst_end = sys_days{y / November / Sunday[1]} + hours{6};
    const hours offset = (time >= dst_start && time < dst_end) ? hours{-4} : hours{-5};
    return local_seconds{time.time_since_epoch() + offset};
}

} // namespace backtest
