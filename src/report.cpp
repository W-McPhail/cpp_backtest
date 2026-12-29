#include "report.hpp"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace backtest {

namespace {

const char* sideName(Side side) {
    return side == Side::Long ? "long" : "short";
}

/// Shortest text for a price: 22980.25 stays "22980.25" and 1.08535 is not cut to "1.09".
std::string price(double value) {
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%.10g", value);
    return buffer;
}

std::string money(double value) {
    char buffer[64];
    std::snprintf(buffer, sizeof(buffer), "%.2f", value);
    return buffer;
}

std::string jsonString(std::string_view text) {
    std::string quoted = "\"";
    for (const char c : text) {
        if (c == '"' || c == '\\') quoted += '\\';
        // Control characters are not legal in JSON strings and never carry meaning here.
        quoted += static_cast<unsigned char>(c) < 0x20 ? ' ' : c;
    }
    return quoted + '"';
}

} // namespace

Report::Report(RunInfo info, std::span<const Bar> bars, const BacktestResult& result)
    : info_(std::move(info))
    , bars_(bars)
    , result_(result)
    , metrics_(computeMetrics(result, bars)) {}

void Report::writeSummary(std::ostream& out) const {
    const auto row = [&out](std::string_view label) -> std::ostream& {
        return out << std::left << std::setw(18) << label << std::right;
    };
    const auto percent = [](double value) { return money(value) + "%"; };

    row("Symbol") << info_.symbol << '\n';
    row("Strategy") << info_.strategy << " (" << info_.params << ")\n";
    if (!bars_.empty()) {
        row("Period") << formatTimestamp(bars_.front().timestamp) << " to "
                      << formatTimestamp(bars_.back().timestamp) << " (" << bars_.size()
                      << " bars)\n";
    }
    if (!result_.stop_reason.empty()) row("Stopped early") << result_.stop_reason << '\n';
    out << '\n';

    row("Initial equity") << money(result_.initial_cash) << '\n';
    row("Final equity") << money(result_.final_equity) << '\n';
    row("Total return") << percent(metrics_.total_return_pct) << '\n';
    row("Buy and hold") << percent(metrics_.buy_hold_return_pct) << '\n';
    row("Max drawdown") << percent(metrics_.max_drawdown_pct) << '\n';
    row("Sharpe ratio") << money(metrics_.sharpe_ratio) << '\n';
    out << '\n';

    row("Closed trades") << metrics_.num_trades << '\n';
    row("Win rate") << percent(metrics_.win_rate_pct) << '\n';
    row("Profit factor") << money(metrics_.profit_factor) << '\n';
    row("Avg trade P&L") << money(metrics_.avg_trade_pnl) << '\n';
    if (result_.open_position != 0) {
        row("Open position") << price(std::abs(result_.open_position))
                             << (result_.open_position > 0 ? " long" : " short") << '\n';
        row("Unrealized P&L") << money(result_.unrealized_pnl) << '\n';
    }
}

void Report::writeTrades(std::ostream& out) const {
    out << "entry_time,exit_time,side,quantity,entry_price,exit_price,pnl,pnl_pct\n";
    for (const Trade& trade : result_.trades) {
        out << formatTimestamp(trade.entry_time) << ',' << formatTimestamp(trade.exit_time) << ','
            << sideName(trade.side) << ',' << price(trade.quantity) << ','
            << price(trade.entry_price) << ',' << price(trade.exit_price) << ',' << money(trade.pnl)
            << ',' << money(trade.pnl_pct) << '\n';
    }
}

void Report::writeEquityCurve(std::ostream& out) const {
    out << "timestamp,equity\n";
    for (std::size_t i = 0; i < result_.equity_curve.size(); ++i) {
        out << formatTimestamp(bars_[i].timestamp) << ',' << money(result_.equity_curve[i]) << '\n';
    }
}

void Report::writeSession(std::ostream& out) const {
    out << "{\n\"symbol\": " << jsonString(info_.symbol)
        << ",\n\"strategy\": " << jsonString(info_.strategy)
        << ",\n\"params\": " << jsonString(info_.params)
        << ",\n\"initial_equity\": " << money(result_.initial_cash)
        << ",\n\"final_equity\": " << money(result_.final_equity)
        << ",\n\"max_drawdown_pct\": " << money(metrics_.max_drawdown_pct)
        << ",\n\"sharpe\": " << money(metrics_.sharpe_ratio) << ",\n\"bars\": [";

    const char* separator = "\n";
    for (const Bar& bar : bars_) {
        out << separator << "{\"t\":\"" << formatTimestamp(bar.timestamp)
            << "\",\"o\":" << price(bar.open) << ",\"h\":" << price(bar.high)
            << ",\"l\":" << price(bar.low) << ",\"c\":" << price(bar.close)
            << ",\"v\":" << price(bar.volume) << '}';
        separator = ",\n";
    }

    out << "\n],\n\"trades\": [";
    separator = "\n";
    for (const Trade& trade : result_.trades) {
        out << separator << "{\"entry_time\":\"" << formatTimestamp(trade.entry_time)
            << "\",\"exit_time\":\"" << formatTimestamp(trade.exit_time) << "\",\"side\":\""
            << sideName(trade.side) << "\",\"quantity\":" << price(trade.quantity)
            << ",\"entry_price\":" << price(trade.entry_price)
            << ",\"exit_price\":" << price(trade.exit_price) << ",\"pnl\":" << money(trade.pnl)
            << '}';
        separator = ",\n";
    }

    // Lines up with "bars" by index. Shorter if the run stopped early.
    out << "\n],\n\"equity\": [";
    separator = "";
    for (const double equity : result_.equity_curve) {
        out << separator << money(equity);
        separator = ",";
    }
    out << "]\n}\n";
}

void Report::writeFiles(const std::filesystem::path& dir) const {
    std::filesystem::create_directories(dir);
    const auto write = [&](const char* name, void (Report::*writer)(std::ostream&) const) {
        const auto path = dir / name;
        std::ofstream file(path);
        (this->*writer)(file);
        file.flush();
        if (!file) throw std::runtime_error("cannot write " + path.string());
    };
    write("report.txt", &Report::writeSummary);
    write("trades.csv", &Report::writeTrades);
    write("equity_curve.csv", &Report::writeEquityCurve);
    write("session.json", &Report::writeSession);
}

} // namespace backtest
