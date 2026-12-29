#pragma once

#include "bar.hpp"

#include <chrono>
#include <filesystem>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace backtest {

/// Bars by symbol, each sorted by time with no duplicates.
/// A file without a symbol column loads under the empty key "".
using BarsBySymbol = std::map<std::string, std::vector<Bar>>;

/// Load a CSV file with a header row. Columns may be in any order and extra ones are ignored:
///   timestamp (or date, datetime, time, ts_event), open, high, low, close, [volume], [symbol]
///
/// Databento's ohlcv CSV layout is accepted as is, including its raw form where prices are
/// integers in units of 1e-9 and times are epoch nanoseconds.
///
/// If `symbol` is given, only its rows are kept (case-insensitive).
/// Throws std::runtime_error naming the file and line when something cannot be read.
BarsBySymbol loadCsv(const std::filesystem::path& file, std::string_view symbol = {});

/// Load a folder where each file *name* is one row in Databento's ohlcv column order and the
/// files are empty. Names that are not rows are ignored.
BarsBySymbol loadDatabentoDir(const std::filesystem::path& dir, std::string_view symbol = {});

/// Combine bars into longer ones aligned to the UTC clock, e.g. 15m bars start at :00, :15,
/// :30 and :45. `bars` must be sorted by time. Intervals with no data produce no bar.
std::vector<Bar> aggregateBars(std::span<const Bar> bars, std::chrono::minutes interval);

/// Parse "15m", "4h" or "1d". Returns nullopt unless the interval divides a day evenly.
std::optional<std::chrono::minutes> parseInterval(std::string_view text);

} // namespace backtest
