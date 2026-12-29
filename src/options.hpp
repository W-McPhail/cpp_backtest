#pragma once

#include "ctm_strategy_simple.hpp"
#include "example_sma_strategy.hpp"
#include "one_point_oh_strategy.hpp"
#include "orb_strategy.hpp"
#include "simulator.hpp"

#include <chrono>
#include <optional>
#include <ostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace backtest {

/// Everything that can be set from the command line.
struct Options {
    std::string data_path = "data/sample_ohlc.csv";
    std::string databento_dir; // used instead of data_path when set
    std::string symbol;        // empty = every symbol in the data
    std::string reports_dir = "reports";
    std::optional<std::chrono::minutes> bar_interval; // empty = leave the bars as they are
    SimulatorConfig simulator;

    std::string strategy = "sma_crossover";
    SmaParams sma;
    CtmParams ctm;
    OrbParams orb;
    OnePointOhParams one_point_oh;

    bool show_help = false;
};

/// The command line could not be understood. what() says why.
class UsageError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

/// Parse the arguments, not including the program name. Throws UsageError on unknown options,
/// missing or out-of-range values, and options the chosen strategy does not use.
Options parseOptions(const std::vector<std::string>& args);

void printHelp(std::ostream& out);

} // namespace backtest
