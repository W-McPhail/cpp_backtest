#include "data_source.hpp"

#include "test_helpers.hpp"

#include <doctest/doctest.h>
#include <fstream>

using namespace backtest;
using namespace std::chrono_literals;
namespace fs = std::filesystem;

namespace {

/// Temporary folder with a random name, removed when the test ends.
class TempDir {
public:
    TempDir()
        : path_(fs::temp_directory_path() /
                ("cpp_backtest_" + std::to_string(std::random_device{}()))) {
        fs::create_directories(path_);
    }
    ~TempDir() { fs::remove_all(path_); }

    fs::path write(const std::string& name, const std::string& content) const {
        std::ofstream(path_ / name, std::ios::binary) << content;
        return path_ / name;
    }
    const fs::path& path() const { return path_; }

private:
    fs::path path_;
};

std::string errorFrom(const std::function<void()>& action) {
    try {
        action();
    } catch (const std::exception& error) {
        return error.what();
    }
    return "";
}

bool contains(const std::string& text, const std::string& part) {
    return text.find(part) != std::string::npos;
}

} // namespace

TEST_CASE("loadCsv finds columns by name and sorts rows by time") {
    const TempDir dir;
    const auto file = dir.write("bars.csv",
                                "\xEF\xBB\xBF" // byte order mark, as written by Excel
                                "Volume,Close,Low,High,Open,Date\r\n"
                                "20,2.5,1.5,3.5,2.0,2024-01-03\r\n"
                                "\r\n"
                                "10,\"1.5\", 0.5 ,2.5,1.0,2024-01-02\r\n");
    const auto data = loadCsv(file);
    REQUIRE(data.size() == 1);
    const auto& bars = data.at("");
    REQUIRE(bars.size() == 2);
    CHECK(bars[0].timestamp == at("2024-01-02"));
    CHECK(bars[0].open == 1.0);
    CHECK(bars[0].high == 2.5);
    CHECK(bars[0].low == 0.5);
    CHECK(bars[0].close == 1.5);
    CHECK(bars[0].volume == 10);
    CHECK(bars[1].timestamp == at("2024-01-03"));
}

TEST_CASE("loadCsv reads Databento files, pretty or raw, and groups them by symbol") {
    const TempDir dir;
    const std::string header =
        "ts_event,rtype,publisher_id,instrument_id,open,high,low,close,volume,symbol\n";
    const auto pretty = dir.write(
        "pretty.csv", header +
                          "2025-08-04T00:00:00.000000000Z,33,1,1,22927.500000000,22939.250000000,"
                          "22916.500000000,22930.500000000,187,NQU5\n"
                          "2025-08-04T00:00:00.000000000Z,33,1,2,6300.000000000,6301.000000000,"
                          "6299.000000000,6300.250000000,90,ESU5\n");
    const auto raw =
        dir.write("raw.csv", header +
                                 "1754265600000000000,33,1,1,22927500000000,22939250000000,"
                                 "22916500000000,22930500000000,187,NQU5\n");

    const auto both = loadCsv(pretty);
    CHECK(both.size() == 2);
    CHECK(both.at("ESU5").at(0).close == 6300.25);

    for (const auto& file : {pretty, raw}) {
        const auto data = loadCsv(file, "nqu5");
        REQUIRE(data.size() == 1);
        const Bar& bar = data.at("NQU5").at(0);
        CHECK(bar.timestamp == at("2025-08-04"));
        CHECK(bar.open == doctest::Approx(22927.5));
        CHECK(bar.close == doctest::Approx(22930.5));
        CHECK(bar.volume == 187);
    }
}

TEST_CASE("loadCsv says what is wrong and where") {
    const TempDir dir;
    const std::string header = "timestamp,open,high,low,close\n";
    const auto load = [&](const std::string& content) {
        return errorFrom([&] { loadCsv(dir.write("bad.csv", content)); });
    };

    CHECK(contains(errorFrom([&] { loadCsv(dir.path() / "missing.csv"); }), "cannot open"));
    CHECK(contains(load("timestamp,open,high,low\n"), "\"close\""));
    CHECK(contains(load(header + "2024-01-01,1,2,0.5,1\n2024-01-02,1,oops,0.5,1\n"), "bad.csv:3"));
    CHECK(contains(load(header + "2024-01-01,1,2,0.5\n"), "bad.csv:2"));   // field missing
    CHECK(contains(load(header + "2024-01-01,1,1,2,1\n"), "bad.csv:2"));   // high below low
    CHECK(contains(load(header + "2024-01-01,1,nan,1,1\n"), "bad.csv:2")); // not a real price
    CHECK(contains(load(header + "01/02/2024,1,2,0.5,1\n"), "bad.csv:2"));
    CHECK(contains(load("date,open,high,low,close,volume\n2024-01-01,1,2,0.5,1,many\n"),
                   "bad.csv:2"));
    CHECK(contains(load(header + "2024-01-01,1,2,0.5,1\n2024-01-01,1,2,0.5,1\n"),
                   "more than one bar at 2024-01-01"));
    CHECK(contains(errorFrom([&] { loadCsv(dir.write("ok.csv", header), "NQU5"); }),
                   "no symbol column"));
}

TEST_CASE("loadDatabentoDir reads rows from file names and skips other files") {
    const TempDir dir;
    dir.write("2025-08-04T00_01_00.000000000Z,33,1,7,2.0,3.0,1.0,2.5,20,NQU5", "");
    dir.write("2025-08-04T00_00_00.000000000Z,33,1,7,1.0,2.0,0.5,1.5,10,NQU5", "");
    dir.write("2025-08-04T00_00_00.000000000Z,33,1,8,9.0,9.0,9.0,9.0,10,ESU5", "");
    dir.write("symbology.json", "{}");

    CHECK(loadDatabentoDir(dir.path()).size() == 2);
    const auto bars = loadDatabentoDir(dir.path(), "nqu5").at("NQU5");
    REQUIRE(bars.size() == 2);
    CHECK(bars[0].timestamp == at("2025-08-04T00:00"));
    CHECK(bars[1].close == 2.5);
    CHECK_THROWS(loadDatabentoDir(dir.path() / "missing"));
}

TEST_CASE("aggregateBars groups by clock time") {
    // One-minute bars from 09:30 to 10:29, closing at 0, 1, 2, ...
    std::vector<Bar> minutes;
    for (int i = 0; i < 60; ++i) {
        const double price = i;
        minutes.push_back(
            {at("2024-01-02T09:30") + i * 1min, price, price + 1, price - 1, price, 10});
    }

    const auto quarters = aggregateBars(minutes, 15min);
    REQUIRE(quarters.size() == 4);
    CHECK(quarters[0].timestamp == at("2024-01-02T09:30"));
    CHECK(quarters[3].timestamp == at("2024-01-02T10:15"));
    CHECK(quarters[1].open == 15);
    CHECK(quarters[1].high == 30);
    CHECK(quarters[1].low == 14);
    CHECK(quarters[1].close == 29);
    CHECK(quarters[1].volume == 150);

    // 09:30 falls inside the 09:00 hour, so the first and last bars are partial.
    const auto hours = aggregateBars(minutes, 60min);
    REQUIRE(hours.size() == 2);
    CHECK(hours[0].timestamp == at("2024-01-02T09:00"));
    CHECK(hours[1].timestamp == at("2024-01-02T10:00"));

    CHECK(aggregateBars({}, 15min).empty());

    const std::vector<Bar> before_1970 = {makeBar(at("1969-12-31T23:50"), 1, 1)};
    CHECK(aggregateBars(before_1970, 15min).at(0).timestamp == at("1969-12-31T23:45"));
}

TEST_CASE("aggregateBars leaves a gap where there is no data") {
    const std::vector<Bar> bars = {makeBar(at("2024-01-02T09:30"), 1, 1),
                                   makeBar(at("2024-01-02T11:05"), 2, 2)};
    const auto result = aggregateBars(bars, 15min);
    REQUIRE(result.size() == 2);
    CHECK(result[1].timestamp == at("2024-01-02T11:00"));
}

TEST_CASE("parseInterval accepts intervals that divide a day") {
    CHECK(parseInterval("1m") == 1min);
    CHECK(parseInterval("5m") == 5min);
    CHECK(parseInterval("4H") == 240min);
    CHECK(parseInterval("1d") == 1440min);
    for (const char* text : {"", "m", "15", "7m", "0m", "-5m", "5h", "2d", "15min", "1.5h"}) {
        CAPTURE(text);
        CHECK_FALSE(parseInterval(text).has_value());
    }
}
