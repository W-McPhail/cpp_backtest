#include "backtester.hpp"
#include "data_source.hpp"
#include "options.hpp"
#include "report.hpp"

#include <exception>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace backtest;

struct StrategyRun {
    std::unique_ptr<IStrategy> strategy;
    std::string params; // settings, as shown in reports
};

/// Register new strategies here and in options.cpp.
StrategyRun createStrategy(const Options& options) {
    std::ostringstream params;
    std::unique_ptr<IStrategy> strategy;

    if (options.strategy == "sma_crossover") {
        const SmaParams& p = options.sma;
        params << "fast=" << p.fast << " slow=" << p.slow << " size=" << p.position_fraction;
        strategy = createSmaCrossoverStrategy(p);
    } else if (options.strategy == "ctm") {
        const CtmParams& p = options.ctm;
        const auto describe = [&](const char* name, const CtmLegParams& leg) {
            params << name << '=' << leg.fast << '/' << leg.medium << '/' << leg.slow
                   << (leg.filter.enabled ? "+kalman " : " ");
        };
        describe("long", p.long_leg);
        describe("short", p.short_leg);
        params << "size=" << p.position_fraction;
        strategy = createCtmStrategy(p);
    } else if (options.strategy == "orb") {
        const OrbParams& p = options.orb;
        const auto clock = [&](std::chrono::minutes time) {
            const std::chrono::hh_mm_ss t{time};
            params << std::setfill('0') << std::setw(2) << t.hours().count() << ':' << std::setw(2)
                   << t.minutes().count();
        };
        params << "session=";
        clock(p.session_open);
        params << '-';
        clock(p.session_close);
        params << (p.clock == SessionClock::Utc ? " UTC" : " ET")
               << " size=" << p.position_fraction;
        strategy = createOrbStrategy(p);
    } else if (options.strategy == "one_point_oh") {
        const OnePointOhParams& p = options.one_point_oh;
        params << "lookback=" << p.lookback << " stop_lookback=" << p.stop_lookback
               << " risk_reward=" << p.risk_reward << " size=" << p.position_fraction;
        strategy = createOnePointOhStrategy(p);
    }
    return {std::move(strategy), params.str()};
}

BarsBySymbol loadData(const Options& options) {
    const bool from_dir = !options.databento_dir.empty();
    const std::string& source = from_dir ? options.databento_dir : options.data_path;
    BarsBySymbol data =
        from_dir ? loadDatabentoDir(source, options.symbol) : loadCsv(source, options.symbol);
    if (data.empty()) {
        throw std::runtime_error("no bars in " + source +
                                 (options.symbol.empty() ? "" : " for symbol " + options.symbol));
    }
    if (options.bar_interval) {
        for (auto& [symbol, bars] : data)
            bars = aggregateBars(bars, *options.bar_interval);
    }
    return data;
}

void runSingle(const Options& options, const std::string& symbol, const std::vector<Bar>& bars) {
    StrategyRun run = createStrategy(options);
    if (bars.size() < run.strategy->warmupBars()) {
        std::cerr << "warning: " << options.strategy << " needs " << run.strategy->warmupBars()
                  << " bars before it can trade, and the data has " << bars.size() << '\n';
    }
    const BacktestResult result = runBacktest(*run.strategy, bars, options.simulator);

    const Report report({symbol, options.strategy, run.params}, bars, result);
    report.writeSummary(std::cout);
    report.writeFiles(options.reports_dir);
    std::cout << "\nReports written to " << options.reports_dir << "/\n";
}

/// Run each symbol in its own account and compare them in one table.
void runAllSymbols(const Options& options, const BarsBySymbol& data) {
    std::ostringstream table;
    table << std::fixed << std::setprecision(2) << options.strategy << " ("
          << createStrategy(options).params << ")\n\n"
          << std::setw(12) << "Symbol" << std::setw(8) << "Bars" << std::setw(11) << "Return %"
          << std::setw(10) << "MaxDD %" << std::setw(9) << "Sharpe" << std::setw(8) << "Trades"
          << std::setw(15) << "Final equity" << '\n';

    for (const auto& [symbol, bars] : data) {
        const StrategyRun run = createStrategy(options);
        table << std::setw(12) << symbol << std::setw(8) << bars.size();
        if (bars.size() < run.strategy->warmupBars()) {
            table << "  skipped, needs " << run.strategy->warmupBars() << " bars\n";
            continue;
        }
        const BacktestResult result = runBacktest(*run.strategy, bars, options.simulator);
        const BacktestMetrics metrics = computeMetrics(result, bars);
        table << std::setw(11) << metrics.total_return_pct << std::setw(10)
              << metrics.max_drawdown_pct << std::setw(9) << metrics.sharpe_ratio << std::setw(8)
              << metrics.num_trades << std::setw(15) << result.final_equity
              << (result.stop_reason.empty() ? "" : "  stopped early") << '\n';
    }

    const auto path = std::filesystem::path(options.reports_dir) / "all_symbols_summary.txt";
    std::filesystem::create_directories(options.reports_dir);
    std::ofstream file(path);
    file << table.str();
    file.flush();
    if (!file) throw std::runtime_error("cannot write " + path.string());
    std::cout << table.str() << "\nSummary written to " << path.string() << '\n';
}

} // namespace

int main(int argc, char* argv[]) {
    try {
        const Options options = parseOptions({argv + 1, argv + argc});
        if (options.show_help) {
            printHelp(std::cout);
            return 0;
        }
        const BarsBySymbol data = loadData(options);
        if (data.size() == 1) {
            const auto& [symbol, bars] = *data.begin();
            const auto file_name = std::filesystem::path(options.data_path).stem().string();
            runSingle(options, symbol.empty() ? file_name : symbol, bars);
        } else {
            runAllSymbols(options, data);
        }
        return 0;
    } catch (const UsageError& error) {
        std::cerr << "error: " << error.what() << "\nRun with --help to see the options.\n";
        return 2;
    } catch (const std::exception& error) {
        std::cerr << "error: " << error.what() << '\n';
        return 1;
    }
}
