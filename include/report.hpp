#pragma once

#include "metrics.hpp"

#include <filesystem>
#include <ostream>
#include <span>
#include <string>

namespace backtest {

/// Labels that identify a run in its reports.
struct RunInfo {
    std::string symbol;
    std::string strategy;
    std::string params;
};

/// Presents one finished run. Keeps references: `bars` and `result` must outlive the report.
class Report {
public:
    Report(RunInfo info, std::span<const Bar> bars, const BacktestResult& result);

    const BacktestMetrics& metrics() const { return metrics_; }

    /// Human-readable summary, shown on the console and saved as report.txt.
    void writeSummary(std::ostream& out) const;

    /// CSV, one row per closed trade.
    void writeTrades(std::ostream& out) const;

    /// CSV, one row per bar.
    void writeEquityCurve(std::ostream& out) const;

    /// JSON with bars, trades and equity, read by viewer/viewer.html.
    void writeSession(std::ostream& out) const;

    /// Write report.txt, trades.csv, equity_curve.csv and session.json into `dir`,
    /// creating it if needed. Throws std::runtime_error if a file cannot be written.
    void writeFiles(const std::filesystem::path& dir) const;

private:
    RunInfo info_;
    std::span<const Bar> bars_;
    const BacktestResult& result_;
    BacktestMetrics metrics_;
};

} // namespace backtest
