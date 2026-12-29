#include "simulator.hpp"

#include "test_helpers.hpp"

#include <doctest/doctest.h>
#include <cmath>
#include <limits>
#include <numeric>

using namespace backtest;
using doctest::Approx;

namespace {

/// Fill `quantity` on a bar that opens and closes at `price`, then mark to market.
void trade(Simulator& simulator, Side side, double quantity, double price,
           Timestamp time = at("2024-01-01")) {
    simulator.placeOrder(side, quantity);
    const Bar bar = makeBar(time, price, price);
    simulator.processOrders(bar);
    simulator.updateEquity(bar);
}

} // namespace

TEST_CASE("a winning long returns its cost plus the profit") {
    Simulator simulator({.initial_cash = 10'000});

    trade(simulator, Side::Long, 10, 100);
    CHECK(simulator.cash() == Approx(9'000));
    CHECK(simulator.equity() == Approx(10'000));

    trade(simulator, Side::Short, 10, 110);
    CHECK(simulator.position() == 0);
    CHECK(simulator.cash() == Approx(10'100));
    CHECK(simulator.equity() == Approx(10'100));
    REQUIRE(simulator.trades().size() == 1);
    CHECK(simulator.trades()[0].side == Side::Long);
    CHECK(simulator.trades()[0].pnl == Approx(100));
    CHECK(simulator.trades()[0].pnl_pct == Approx(10));
}

TEST_CASE("a losing short reduces equity") {
    Simulator simulator({.initial_cash = 10'000});
    trade(simulator, Side::Short, 10, 100);
    CHECK(simulator.cash() == Approx(11'000));
    CHECK(simulator.equity() == Approx(10'000));

    trade(simulator, Side::Long, 10, 110);
    CHECK(simulator.equity() == Approx(9'900));
    CHECK(simulator.trades().at(0).side == Side::Short);
    CHECK(simulator.trades().at(0).pnl == Approx(-100));
}

TEST_CASE("commission is charged on the way in and on the way out") {
    Simulator simulator({.initial_cash = 10'000, .commission = 5});
    trade(simulator, Side::Long, 10, 100);
    CHECK(simulator.equity() == Approx(9'995));
    CHECK(simulator.unrealizedPnl() == Approx(-5));

    trade(simulator, Side::Short, 10, 100);
    CHECK(simulator.equity() == Approx(9'990));
    CHECK(simulator.trades().at(0).pnl == Approx(-10));
}

TEST_CASE("slippage makes every fill worse") {
    Simulator simulator({.initial_cash = 10'000, .slippage = 0.01});
    trade(simulator, Side::Long, 10, 100);
    trade(simulator, Side::Short, 10, 100);
    trade(simulator, Side::Short, 10, 100);
    trade(simulator, Side::Long, 10, 100);

    REQUIRE(simulator.trades().size() == 2);
    CHECK(simulator.trades()[0].entry_price == Approx(101)); // buy to open
    CHECK(simulator.trades()[0].exit_price == Approx(99));   // sell to close
    CHECK(simulator.trades()[1].entry_price == Approx(99));  // sell to open
    CHECK(simulator.trades()[1].exit_price == Approx(101));  // buy to close
    CHECK(simulator.equity() == Approx(10'000 - 20 - 20));
}

TEST_CASE("slippage also hurts when the price is negative") {
    Simulator simulator({.initial_cash = 10'000, .slippage = 0.01});
    trade(simulator, Side::Long, 10, -100);
    trade(simulator, Side::Short, 10, -100);
    CHECK(simulator.trades().at(0).entry_price == Approx(-99));
    CHECK(simulator.trades().at(0).exit_price == Approx(-101));
    CHECK(simulator.equity() == Approx(10'000 - 20));
}

TEST_CASE("the multiplier scales profit but not commission") {
    Simulator simulator({.initial_cash = 100'000, .commission = 2, .multiplier = 20});
    trade(simulator, Side::Long, 1, 20'000);
    trade(simulator, Side::Short, 1, 20'010);
    CHECK(simulator.trades().at(0).pnl == Approx(10 * 20 - 4));
    CHECK(simulator.equity() == Approx(100'196));
}

TEST_CASE("a trade records when the position was opened, not the previous bar") {
    Simulator simulator;
    trade(simulator, Side::Long, 1, 100, at("2024-01-01"));
    for (const char* day : {"2024-01-02", "2024-01-03", "2024-01-04"}) {
        simulator.updateEquity(makeBar(at(day), 100, 100));
    }
    trade(simulator, Side::Short, 1, 100, at("2024-01-05"));
    CHECK(simulator.trades().at(0).entry_time == at("2024-01-01"));
    CHECK(simulator.trades().at(0).exit_time == at("2024-01-05"));
}

TEST_CASE("adding to a position averages the entry, and a partial close keeps it") {
    Simulator simulator({.initial_cash = 10'000});
    trade(simulator, Side::Long, 10, 100);
    trade(simulator, Side::Long, 30, 120);
    trade(simulator, Side::Short, 10, 130);

    CHECK(simulator.position() == Approx(30));
    CHECK(simulator.trades().at(0).entry_price == Approx(115));
    CHECK(simulator.trades().at(0).pnl == Approx(150));
    CHECK(simulator.unrealizedPnl() == Approx(30 * 15));
}

TEST_CASE("an order larger than the position closes it and opens the other way") {
    Simulator simulator({.initial_cash = 10'000, .commission = 3});
    trade(simulator, Side::Long, 10, 100);
    trade(simulator, Side::Short, 15, 110);

    CHECK(simulator.position() == Approx(-5));
    REQUIRE(simulator.trades().size() == 1);
    CHECK(simulator.trades()[0].quantity == Approx(10));
    // The second fee covers 15 units, 10 of which belong to this trade.
    CHECK(simulator.trades()[0].pnl == Approx(100 - 3 - 2));
    CHECK(simulator.unrealizedPnl() == Approx(-1));
    CHECK(simulator.equity() == Approx(10'000 + 100 - 6));
}

TEST_CASE("orders that cannot fill are ignored, and a new order replaces a pending one") {
    Simulator simulator;
    trade(simulator, Side::Long, 0, 100);
    trade(simulator, Side::Long, -5, 100);
    trade(simulator, Side::Long, std::numeric_limits<double>::quiet_NaN(), 100);
    CHECK(simulator.position() == 0);
    CHECK(simulator.equity() == 100'000);

    simulator.placeOrder(Side::Long, 10);
    trade(simulator, Side::Short, 3, 100);
    CHECK(simulator.position() == Approx(-3));
}

TEST_CASE("the account always agrees with the trade log") {
    for (unsigned seed = 1; seed <= 20; ++seed) {
        CAPTURE(seed);
        std::mt19937 rng(seed);
        std::uniform_real_distribution<double> price(50, 150);
        std::uniform_real_distribution<double> quantity(0.1, 20);
        const SimulatorConfig config{
            .initial_cash = 50'000, .commission = 1.5, .slippage = 0.002, .multiplier = 2};
        Simulator simulator(config);

        for (int i = 0; i < 500; ++i) {
            // Random sizes and sides cover opens, adds, partial closes, exact closes and flips.
            const Side side = rng() % 2 ? Side::Long : Side::Short;
            const double held = simulator.position();
            if (i % 7 == 0 && held != 0) {
                simulator.placeOrder(held > 0 ? Side::Short : Side::Long, std::abs(held));
            } else {
                simulator.placeOrder(side, quantity(rng));
            }
            const Bar bar = makeBar(at("2024-01-01"), price(rng), price(rng));
            simulator.processOrders(bar);
            simulator.updateEquity(bar);

            const auto& trades = simulator.trades();
            const double realized =
                std::accumulate(trades.begin(), trades.end(), 0.0,
                                [](double sum, const Trade& t) { return sum + t.pnl; });
            REQUIRE(simulator.equity() ==
                    Approx(config.initial_cash + realized + simulator.unrealizedPnl()));
        }
    }
}
