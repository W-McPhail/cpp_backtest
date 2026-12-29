#include "options.hpp"

#include <doctest/doctest.h>
#include <sstream>

using namespace backtest;
using namespace std::chrono_literals;

TEST_CASE("parseOptions reads values into the right settings") {
    const Options options =
        parseOptions({"--strategy", "ctm", "--fast", "5", "--slow", "50", "--size", "0.25", "--bar",
                      "15m", "--cash", "5e4", "--slippage", "0.0001", "--ctm-kalman-long"});
    CHECK(options.strategy == "ctm");
    CHECK(options.ctm.long_leg.fast == 5);
    CHECK(options.ctm.long_leg.slow == 50);
    CHECK(options.ctm.long_leg.filter.enabled);
    CHECK(options.ctm.short_leg.fast == 5);
    CHECK(options.ctm.short_leg.slow == 333);
    CHECK_FALSE(options.ctm.short_leg.filter.enabled);
    CHECK(options.ctm.position_fraction == 0.25);
    CHECK(options.bar_interval == 15min);
    CHECK(options.simulator.initial_cash == 50'000);
    CHECK(options.simulator.slippage == 0.0001);
}

TEST_CASE("parseOptions keeps each strategy's own defaults") {
    const Options options = parseOptions({});
    CHECK(options.strategy == "sma_crossover");
    CHECK(options.sma.fast == 9);
    CHECK(options.ctm.long_leg.fast == 22);
    CHECK(options.orb.position_fraction == 0.15);
    CHECK_FALSE(options.bar_interval.has_value());
}

TEST_CASE("parseOptions reads ORB session times") {
    const Options options = parseOptions(
        {"--strategy", "orb", "--orb-open", "08:00", "--orb-close", "16:30", "--orb-clock", "utc"});
    CHECK(options.orb.session_open == 8h);
    CHECK(options.orb.session_close == 16h + 30min);
    CHECK(options.orb.clock == SessionClock::Utc);
}

TEST_CASE("parseOptions refuses input it cannot honour") {
    const std::vector<std::vector<std::string>> bad = {
        {"--comission", "5"},                         // typo
        {"--cash"},                                   // no value
        {"--cash", "lots"},                           // not a number
        {"--cash", "100x"},                           // trailing text
        {"--cash", "0"},                              // out of range
        {"--cash", "inf"},                            // out of range
        {"--size", "0"},                              // out of range
        {"--slippage", "nan"},                        // out of range
        {"--fast", "2.5"},                            // not whole
        {"--fast", "30"},                             // not below --slow
        {"--bar", "7m"},                              // does not divide a day
        {"--strategy", "macd"},                       // unknown
        {"--strategy", "orb", "--fast", "5"},         // orb has no averages
        {"--risk-reward", "2"},                       // not used by sma_crossover
        {"--strategy", "orb", "--orb-open", "9"},     // not a time
        {"--strategy", "orb", "--orb-open", "17:00"}, // after the close
    };
    for (const auto& args : bad) {
        CAPTURE(args.back());
        CHECK_THROWS_AS(parseOptions(args), UsageError);
    }
}

TEST_CASE("the error names the option at fault") {
    CHECK_THROWS_WITH(parseOptions({"--commission", "-1"}), "--commission: -1 is out of range");
    CHECK_THROWS_WITH(parseOptions({"--strategy", "orb", "--fast", "5"}),
                      "--fast has no effect on orb");
}

TEST_CASE("--help lists every option") {
    CHECK(parseOptions({"--help"}).show_help);
    std::ostringstream help;
    printHelp(help);
    for (const char* name : {"--data", "--multiplier", "--orb-clock", "--risk-reward"}) {
        CHECK(help.str().find(name) != std::string::npos);
    }
}
