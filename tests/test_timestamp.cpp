#include "timestamp.hpp"

#include <doctest/doctest.h>

using namespace backtest;
using namespace std::chrono_literals;

TEST_CASE("parseTimestamp reads the formats data vendors use") {
    const Timestamp expected = std::chrono::sys_days{std::chrono::August / 4 / 2025} + 13h + 31min;
    for (const char* text : {
             "2025-08-04T13:31",
             "2025-08-04 13:31:00",
             "2025-08-04T13:31:00Z",
             "2025-08-04T13:31:00.000000000Z",
             "2025-08-04T13_31_00.000000000Z", // Databento row used as a Windows file name
             "2025-08-04 09:31:00-04:00",      // pandas and yfinance
             "2025-08-04T19:01:00+0530",
             "1754314260000000000", // nanoseconds since the epoch
         }) {
        CAPTURE(text);
        REQUIRE(parseTimestamp(text).has_value());
        CHECK(*parseTimestamp(text) == expected);
    }
    CHECK(parseTimestamp("2025-08-04") == std::chrono::sys_days{std::chrono::August / 4 / 2025});
}

TEST_CASE("parseTimestamp rejects anything else") {
    for (const char* text :
         {"", "hello", "2025-13-01", "2025-02-30", "2025-8-4", "08/04/2025", "2025-08-04T",
          "2025-08-04T25:00", "2025-08-04T13:60", "2025-08-04T13:31:00 EST", "2025-08-04T13:31+",
          "2025-08-04T13:31+99:00", "20250804", "1754314260000"}) { // milliseconds since the epoch
        CAPTURE(text);
        CHECK_FALSE(parseTimestamp(text).has_value());
    }
}

TEST_CASE("formatTimestamp round-trips") {
    CHECK(formatTimestamp(*parseTimestamp("2024-02-29 23:59:58")) == "2024-02-29T23:59:58Z");
    CHECK(formatTimestamp(Timestamp{}) == "1970-01-01T00:00:00Z");
}

TEST_CASE("toUsEastern follows daylight saving time") {
    const auto time_of_day = [](const char* utc) {
        const auto local = toUsEastern(*parseTimestamp(utc));
        return local - std::chrono::floor<std::chrono::days>(local);
    };
    CHECK(time_of_day("2025-08-04T13:30") == 9h + 30min);
    CHECK(time_of_day("2025-12-01T14:30") == 9h + 30min);
    // Clocks go forward on 9 March 2025 and back on 2 November 2025.
    CHECK(time_of_day("2025-03-09T06:59") == 1h + 59min);
    CHECK(time_of_day("2025-03-09T07:00") == 3h);
    CHECK(time_of_day("2025-11-02T05:59") == 1h + 59min);
    CHECK(time_of_day("2025-11-02T06:00") == 1h);
}
