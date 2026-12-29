#include "data_source.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <initializer_list>
#include <stdexcept>

namespace fs = std::filesystem;

namespace backtest {

namespace {

/// Where each field sits in a row.
struct Columns {
    std::size_t time{0};
    std::size_t open{0};
    std::size_t high{0};
    std::size_t low{0};
    std::size_t close{0};
    std::optional<std::size_t> volume;
    std::optional<std::size_t> symbol;
    bool databento{false}; // prices without a decimal point are in units of 1e-9
};

/// Databento's documented ohlcv layout:
/// ts_event,rtype,publisher_id,instrument_id,open,high,low,close,volume,symbol
constexpr Columns kDatabentoColumns{0, 4, 5, 6, 7, 8, 9, true};
constexpr double kDatabentoPriceScale = 1e-9;

char toLower(char c) {
    return static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
}

bool equalsIgnoreCase(std::string_view a, std::string_view b) {
    return std::equal(a.begin(), a.end(), b.begin(), b.end(),
                      [](char x, char y) { return toLower(x) == toLower(y); });
}

/// Split a row into fields, dropping surrounding whitespace and quotes.
/// The views point into `line`. `fields` is reused between rows to avoid allocating.
void splitRow(std::string_view line, std::vector<std::string_view>& fields) {
    constexpr std::string_view kPadding = " \t\r\"";
    fields.clear();
    while (true) {
        const std::size_t comma = line.find(',');
        std::string_view field = line.substr(0, comma);
        field.remove_prefix(std::min(field.find_first_not_of(kPadding), field.size()));
        field = field.substr(0, field.find_last_not_of(kPadding) + 1);
        fields.push_back(field);
        if (comma == std::string_view::npos) return;
        line.remove_prefix(comma + 1);
    }
}

/// `text` must point into a null-terminated buffer, which every row here does.
std::optional<double> parseNumber(std::string_view text) {
    // strtod rather than from_chars: Apple's standard library still lacks the double overload.
    if (text.empty()) return std::nullopt;
    char* end = nullptr;
    const double value = std::strtod(text.data(), &end);
    if (end != text.data() + text.size() || !std::isfinite(value)) return std::nullopt;
    return value;
}

std::optional<std::size_t> findColumn(const std::vector<std::string_view>& header,
                                      std::initializer_list<std::string_view> names) {
    for (const std::string_view name : names) {
        for (std::size_t i = 0; i < header.size(); ++i) {
            if (equalsIgnoreCase(header[i], name)) return i;
        }
    }
    return std::nullopt;
}

Columns readHeader(const std::vector<std::string_view>& header, const fs::path& file) {
    const auto require = [&](std::initializer_list<std::string_view> names) {
        const auto index = findColumn(header, names);
        if (!index) {
            throw std::runtime_error(file.string() + ": no \"" + std::string(*names.begin()) +
                                     "\" column in the header");
        }
        return *index;
    };
    Columns columns;
    columns.time = require({"timestamp", "date", "datetime", "time", "ts_event"});
    columns.open = require({"open", "o"});
    columns.high = require({"high", "h"});
    columns.low = require({"low", "l"});
    columns.close = require({"close", "c"});
    columns.volume = findColumn(header, {"volume", "vol", "v"});
    columns.symbol = findColumn(header, {"symbol", "ticker"});
    columns.databento = findColumn(header, {"ts_event"}).has_value();
    return columns;
}

/// Returns nullopt if a field is missing, is not a number, or high is below low.
std::optional<Bar> parseRow(const std::vector<std::string_view>& fields, const Columns& columns) {
    const auto field = [&](std::size_t index) {
        return index < fields.size() ? fields[index] : std::string_view{};
    };
    const auto price = [&](std::size_t index) {
        auto value = parseNumber(field(index));
        const bool fixed_point =
            columns.databento && field(index).find('.') == std::string_view::npos;
        if (value && fixed_point) *value *= kDatabentoPriceScale;
        return value;
    };

    const auto time = parseTimestamp(field(columns.time));
    const auto open = price(columns.open);
    const auto high = price(columns.high);
    const auto low = price(columns.low);
    const auto close = price(columns.close);
    if (!time || !open || !high || !low || !close || *high < *low) return std::nullopt;

    double volume = 0; // often left blank, for example in FX data
    if (columns.volume && !field(*columns.volume).empty()) {
        const auto parsed = parseNumber(field(*columns.volume));
        if (!parsed) return std::nullopt;
        volume = *parsed;
    }
    return Bar{*time, *open, *high, *low, *close, volume};
}

/// Add a row's bar to `result`, unless it belongs to a symbol that was filtered out.
/// Returns false if the row could not be parsed.
bool addRow(const std::vector<std::string_view>& fields, const Columns& columns,
            std::string_view wanted_symbol, BarsBySymbol& result) {
    std::string_view symbol;
    if (columns.symbol) {
        if (*columns.symbol >= fields.size()) return false;
        symbol = fields[*columns.symbol];
        if (!wanted_symbol.empty() && !equalsIgnoreCase(symbol, wanted_symbol)) return true;
    }
    const auto bar = parseRow(fields, columns);
    if (!bar) return false;
    result[std::string(symbol)].push_back(*bar);
    return true;
}

void sortByTime(BarsBySymbol& result, const fs::path& source) {
    for (auto& [symbol, bars] : result) {
        std::sort(bars.begin(), bars.end(),
                  [](const Bar& a, const Bar& b) { return a.timestamp < b.timestamp; });
        const auto duplicate = std::adjacent_find(
            bars.begin(), bars.end(),
            [](const Bar& a, const Bar& b) { return a.timestamp == b.timestamp; });
        if (duplicate != bars.end()) {
            throw std::runtime_error(source.string() + ": more than one bar" +
                                     (symbol.empty() ? "" : " for " + symbol) + " at " +
                                     formatTimestamp(duplicate->timestamp));
        }
    }
}

} // namespace

BarsBySymbol loadCsv(const fs::path& file, std::string_view symbol) {
    std::ifstream in(file);
    if (!in) throw std::runtime_error("cannot open " + file.string());

    std::string line;
    std::getline(in, line);
    if (line.starts_with("\xEF\xBB\xBF")) line.erase(0, 3); // UTF-8 byte order mark

    std::vector<std::string_view> fields;
    splitRow(line, fields);
    const Columns columns = readHeader(fields, file);
    if (!symbol.empty() && !columns.symbol) {
        throw std::runtime_error(file.string() + ": cannot select a symbol, the file has no " +
                                 "symbol column");
    }

    BarsBySymbol result;
    for (std::size_t line_number = 2; std::getline(in, line); ++line_number) {
        if (line.find_first_not_of(" \t\r") == std::string::npos) continue;
        splitRow(line, fields);
        if (!addRow(fields, columns, symbol, result)) {
            throw std::runtime_error(file.string() + ":" + std::to_string(line_number) +
                                     ": not a valid OHLC row: " + line);
        }
    }
    sortByTime(result, file);
    return result;
}

BarsBySymbol loadDatabentoDir(const fs::path& dir, std::string_view symbol) {
    if (!fs::is_directory(dir)) throw std::runtime_error("not a directory: " + dir.string());

    BarsBySymbol result;
    std::vector<std::string_view> fields;
    for (const auto& entry : fs::directory_iterator(dir)) {
        const std::string name = entry.path().filename().string();
        splitRow(name, fields);
        addRow(fields, kDatabentoColumns, symbol, result);
    }
    sortByTime(result, dir);
    return result;
}

std::vector<Bar> aggregateBars(std::span<const Bar> bars, std::chrono::minutes interval) {
    std::vector<Bar> result;
    for (const Bar& bar : bars) {
        const auto midnight = std::chrono::floor<std::chrono::days>(bar.timestamp);
        const Timestamp start = midnight + (bar.timestamp - midnight) / interval * interval;
        if (result.empty() || result.back().timestamp != start) {
            result.push_back(bar);
            result.back().timestamp = start;
            continue;
        }
        Bar& current = result.back();
        current.high = std::max(current.high, bar.high);
        current.low = std::min(current.low, bar.low);
        current.close = bar.close;
        current.volume += bar.volume;
    }
    return result;
}

std::optional<std::chrono::minutes> parseInterval(std::string_view text) {
    int count = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), count);
    const std::string_view unit = text.substr(static_cast<std::size_t>(end - text.data()));
    if (error != std::errc{} || count < 1 || count > 1440 || unit.size() != 1) return std::nullopt;

    int minutes = 0;
    switch (toLower(unit.front())) {
    case 'm': minutes = count; break;
    case 'h': minutes = count * 60; break;
    case 'd': minutes = count * 1440; break;
    default: return std::nullopt;
    }
    if (1440 % minutes != 0) return std::nullopt;
    return std::chrono::minutes{minutes};
}

} // namespace backtest
