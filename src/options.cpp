#include "options.hpp"

#include "data_source.hpp"

#include <algorithm>
#include <array>
#include <iomanip>
#include <limits>
#include <string_view>

namespace backtest {

namespace {

constexpr double kNoLimit = std::numeric_limits<double>::max(); // still refuses "inf"
constexpr std::array<std::string_view, 4> kStrategies = {"sma_crossover", "ctm", "orb",
                                                         "one_point_oh"};

double toNumber(const std::string& text, double min, double max) {
    std::size_t used = 0;
    double value = 0;
    try {
        value = std::stod(text, &used);
    } catch (const std::exception&) {
        used = 0;
    }
    if (used == 0 || used != text.size())
        throw UsageError("expected a number, got \"" + text + "\"");
    if (!(value >= min && value <= max)) throw UsageError(text + " is out of range");
    return value;
}

int toCount(const std::string& text, int min) {
    const double value = toNumber(text, min, 1'000'000);
    if (value != static_cast<int>(value)) throw UsageError("expected a whole number, got " + text);
    return static_cast<int>(value);
}

std::chrono::minutes toTimeOfDay(const std::string& text) {
    // Borrow the timestamp parser, so "9:30" and "25:00" are rejected here too.
    const auto time = text.size() == 5 ? parseTimestamp("1970-01-01T" + text) : std::nullopt;
    if (!time) throw UsageError("expected a time like 09:30, got \"" + text + "\"");
    return std::chrono::duration_cast<std::chrono::minutes>(time->time_since_epoch());
}

std::chrono::minutes toInterval(const std::string& text) {
    const auto interval = parseInterval(text);
    if (!interval) {
        throw UsageError("expected an interval that divides a day, like 5m, 1h or 1d, got \"" +
                         text + "\"");
    }
    return *interval;
}

SessionClock toClock(const std::string& text) {
    if (text == "et") return SessionClock::UsEastern;
    if (text == "utc") return SessionClock::Utc;
    throw UsageError("expected et or utc, got \"" + text + "\"");
}

/// One command-line option. The same table drives parsing and --help, so they always agree.
struct OptionSpec {
    std::string_view name;
    std::string_view value; // placeholder shown in --help; empty for switches
    std::string_view help;
    std::vector<std::string_view> strategies; // the ones that use it; empty = all
    void (*apply)(Options&, const std::string&);
};

const std::vector<OptionSpec>& optionSpecs() {
    using Text = const std::string;
    // clang-format off
    static const std::vector<OptionSpec> specs = {
        // Data
        {"--data", "FILE", "CSV file to load (default data/sample_ohlc.csv)", {},
            [](Options& o, Text& v) { o.data_path = v; }},
        {"--databento-dir", "DIR", "instead of --data: a folder whose file names are the rows", {},
            [](Options& o, Text& v) { o.databento_dir = v; }},
        {"--symbol", "NAME", "run one symbol only (default: every symbol in the data)", {},
            [](Options& o, Text& v) { o.symbol = v; }},
        {"--bar", "INTERVAL", "combine bars first, e.g. 5m, 15m, 1h, 1d", {},
            [](Options& o, Text& v) { o.bar_interval = toInterval(v); }},
        {"--reports-dir", "DIR", "where to write reports (default reports)", {},
            [](Options& o, Text& v) { o.reports_dir = v; }},

        // Account
        {"--cash", "N", "initial cash (default 100000)", {},
            [](Options& o, Text& v) { o.simulator.initial_cash = toNumber(v, 1, kNoLimit); }},
        {"--commission", "N", "flat fee per order, paid in and out (default 0)", {},
            [](Options& o, Text& v) { o.simulator.commission = toNumber(v, 0, kNoLimit); }},
        {"--slippage", "FRACTION", "adverse move on every fill, 0.0001 = 1 bp (default 0)", {},
            [](Options& o, Text& v) { o.simulator.slippage = toNumber(v, 0, 0.5); }},
        {"--multiplier", "N", "money per point per unit, e.g. 20 for NQ futures (default 1)", {},
            [](Options& o, Text& v) { o.simulator.multiplier = toNumber(v, 1e-9, kNoLimit); }},

        // Strategy
        {"--strategy", "NAME", "sma_crossover (default), ctm, orb or one_point_oh", {},
            [](Options& o, Text& v) { o.strategy = v; }},
        {"--size", "FRACTION", "position size as a fraction of equity, up to 10", {},
            [](Options& o, Text& v) {
                o.sma.position_fraction = o.ctm.position_fraction = o.orb.position_fraction =
                    o.one_point_oh.position_fraction = toNumber(v, 1e-6, 10);
            }},
        {"--fast", "N", "fast average (default 9, ctm 22)", {"sma_crossover", "ctm"},
            [](Options& o, Text& v) {
                o.sma.fast = o.ctm.long_leg.fast = o.ctm.long_leg.medium = o.ctm.short_leg.fast =
                    o.ctm.short_leg.medium = toCount(v, 1);
            }},
        {"--slow", "N", "slow average (default 21, ctm 70 for longs)", {"sma_crossover", "ctm"},
            [](Options& o, Text& v) { o.sma.slow = o.ctm.long_leg.slow = toCount(v, 1); }},
        {"--ctm-kalman", "", "only enter when the trend filter agrees", {"ctm"},
            [](Options& o, Text&) {
                o.ctm.long_leg.filter.enabled = o.ctm.short_leg.filter.enabled = true;
            }},
        {"--ctm-kalman-long", "", "same, longs only", {"ctm"},
            [](Options& o, Text&) { o.ctm.long_leg.filter.enabled = true; }},
        {"--ctm-kalman-short", "", "same, shorts only", {"ctm"},
            [](Options& o, Text&) { o.ctm.short_leg.filter.enabled = true; }},
        {"--orb-open", "HH:MM", "session open (default 09:30)", {"orb"},
            [](Options& o, Text& v) { o.orb.session_open = toTimeOfDay(v); }},
        {"--orb-close", "HH:MM", "session close, flat by then (default 16:00)", {"orb"},
            [](Options& o, Text& v) { o.orb.session_close = toTimeOfDay(v); }},
        {"--orb-clock", "et|utc", "clock for those times (default et, New York)", {"orb"},
            [](Options& o, Text& v) { o.orb.clock = toClock(v); }},
        {"--lookback", "N", "bars in each trendline (default 20)", {"one_point_oh"},
            [](Options& o, Text& v) { o.one_point_oh.lookback = toCount(v, 2); }},
        {"--stop-lookback", "N", "bars searched for the stop (default 20)", {"one_point_oh"},
            [](Options& o, Text& v) { o.one_point_oh.stop_lookback = toCount(v, 1); }},
        {"--risk-reward", "N", "target distance / stop distance (default 3)", {"one_point_oh"},
            [](Options& o, Text& v) { o.one_point_oh.risk_reward = toNumber(v, 0.01, 100); }},

        {"--help", "", "show this help", {},
            [](Options& o, Text&) { o.show_help = true; }},
    };
    // clang-format on
    return specs;
}

const OptionSpec& findSpec(const std::string& name) {
    const auto& specs = optionSpecs();
    const auto found =
        std::find_if(specs.begin(), specs.end(), [&](const auto& s) { return s.name == name; });
    if (found == specs.end()) throw UsageError("unknown option " + name);
    return *found;
}

} // namespace

Options parseOptions(const std::vector<std::string>& args) {
    Options options;
    std::vector<const OptionSpec*> used;

    for (std::size_t i = 0; i < args.size(); ++i) {
        const OptionSpec& spec = findSpec(args[i]);
        std::string value;
        if (!spec.value.empty()) {
            if (i + 1 == args.size()) throw UsageError(args[i] + " needs a value");
            value = args[++i];
        }
        try {
            spec.apply(options, value);
        } catch (const UsageError& error) {
            throw UsageError(std::string(spec.name) + ": " + error.what());
        }
        used.push_back(&spec);
    }

    if (std::find(kStrategies.begin(), kStrategies.end(), options.strategy) == kStrategies.end()) {
        throw UsageError("unknown strategy \"" + options.strategy + "\"");
    }
    // An option that does nothing usually means the run is not the one the user had in mind.
    for (const OptionSpec* spec : used) {
        const auto& allowed = spec->strategies;
        if (!allowed.empty() &&
            std::find(allowed.begin(), allowed.end(), options.strategy) == allowed.end()) {
            throw UsageError(std::string(spec->name) + " has no effect on " + options.strategy);
        }
    }
    if (options.strategy == "sma_crossover" && options.sma.fast >= options.sma.slow) {
        throw UsageError("--fast must be smaller than --slow");
    }
    if (options.orb.session_open >= options.orb.session_close) {
        throw UsageError("--orb-open must be before --orb-close");
    }
    return options;
}

void printHelp(std::ostream& out) {
    out << "Usage: backtester [options]\n\n"
           "Runs a trading strategy over OHLC bars and writes the results to reports/.\n"
           "With no options, runs sma_crossover on the sample data.\n\n";
    for (const OptionSpec& spec : optionSpecs()) {
        const std::string left = "  " + std::string(spec.name) + " " + std::string(spec.value);
        out << std::left << std::setw(28) << left << spec.help;
        if (!spec.strategies.empty()) {
            out << " [";
            for (std::size_t i = 0; i < spec.strategies.size(); ++i) {
                out << (i > 0 ? ", " : "") << spec.strategies[i];
            }
            out << ']';
        }
        out << '\n';
    }
}

} // namespace backtest
