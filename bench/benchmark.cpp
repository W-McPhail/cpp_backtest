// Measures how many bars per second the engine processes for each strategy, on a random walk.
// Usage: benchmark [number of bars, default 1000000]

#include "backtester.hpp"
#include "ctm_strategy_simple.hpp"
#include "example_sma_strategy.hpp"
#include "one_point_oh_strategy.hpp"
#include "orb_strategy.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>
#include <random>
#include <utility>
#include <vector>

using namespace backtest;

namespace {

std::vector<Bar> randomWalk(std::size_t count) {
    std::mt19937_64 rng(1);
    std::normal_distribution<double> move(0, 1);
    std::vector<Bar> bars;
    bars.reserve(count);
    double price = 5000;
    Timestamp time{};
    for (std::size_t i = 0; i < count; ++i, time += std::chrono::minutes{1}) {
        const double open = price;
        price = std::max(100.0, price + move(rng));
        bars.push_back(
            {time, open, std::max(open, price) + 0.5, std::min(open, price) - 0.5, price, 1});
    }
    return bars;
}

} // namespace

int main(int argc, char* argv[]) {
    const auto count = argc > 1 ? std::strtoull(argv[1], nullptr, 10) : 1'000'000ULL;
    const std::vector<Bar> bars = randomWalk(static_cast<std::size_t>(count));

    const std::vector<std::pair<const char*, std::function<std::unique_ptr<IStrategy>()>>>
        strategies = {
            {"sma_crossover", [] { return createSmaCrossoverStrategy(); }},
            {"ctm", [] { return createCtmStrategy(); }},
            {"orb", [] { return createOrbStrategy(); }},
            {"one_point_oh", [] { return createOnePointOhStrategy(); }},
    };

    std::printf("%zu bars, best of 5 runs\n", bars.size());
    for (const auto& [name, create] : strategies) {
        double best = 0;
        std::size_t trades = 0;
        for (int run = 0; run < 5; ++run) {
            const auto strategy = create();
            // Enough cash that no strategy goes broke and stops early.
            const auto start = std::chrono::steady_clock::now();
            const BacktestResult result = runBacktest(*strategy, bars, {.initial_cash = 1e9});
            const std::chrono::duration<double> elapsed = std::chrono::steady_clock::now() - start;
            best =
                std::max(best, static_cast<double>(result.equity_curve.size()) / elapsed.count());
            trades = result.trades.size();
        }
        std::printf("%-14s %7.1f million bars/s  (%zu trades)\n", name, best / 1e6, trades);
    }
}
