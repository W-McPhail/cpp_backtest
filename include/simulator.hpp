#pragma once

#include "bar.hpp"
#include "order.hpp"

#include <optional>
#include <vector>

namespace backtest {

/// A closed (or partly closed) position.
struct Trade {
    Timestamp entry_time{};
    Timestamp exit_time{};
    Side side{Side::Long};
    double quantity{0};
    double entry_price{0}; // average, if the position was built in several fills
    double exit_price{0};
    double pnl{0};     // net of the commission paid to enter and to exit
    double pnl_pct{0}; // pnl as a percentage of the notional at entry
};

struct SimulatorConfig {
    double initial_cash{100'000.0};
    double commission{0.0}; // flat fee per order, so a round trip pays it twice
    double slippage{0.0};   // fraction of the price, always against the trader (0.0001 = 1 bp)
    double multiplier{1.0}; // money per point per unit: 1 for shares, 20 for NQ futures
};

/// Fills orders and keeps the books.
///
/// Cash moves by the full notional on every fill, so after each bar the account can be
/// checked against the trade log:
///
///     equity == initial_cash + sum of trade P&L + unrealized P&L
///
/// The tests assert this under random order flow.
class Simulator {
public:
    explicit Simulator(const SimulatorConfig& config = {});

    /// Queue a market order for the next bar. Replaces any order still pending.
    void placeOrder(Side side, double quantity);

    /// Fill the pending order, if there is one, at this bar's open.
    void processOrders(const Bar& bar);

    /// Mark the position at this bar's close and add a point to the equity curve.
    void updateEquity(const Bar& bar);

    double position() const { return position_; }
    double cash() const { return cash_; }
    double equity() const { return equity_; }

    /// Open P&L at the last mark, net of the commission paid to enter.
    double unrealizedPnl() const;

    const std::vector<Trade>& trades() const { return trades_; }
    const std::vector<double>& equityCurve() const { return equity_curve_; }

private:
    void increasePosition(double signed_quantity, double price, double fee, Timestamp time);
    void reducePosition(double quantity, double price, double fee, Timestamp time);

    SimulatorConfig config_;
    std::optional<Order> pending_order_;

    double cash_;
    double equity_;
    double last_close_{0};

    double position_{0};   // signed: + long, - short
    double avg_entry_{0};  // average fill price of the open position
    double entry_fees_{0}; // commission paid on the open position, not yet booked to a trade
    Timestamp entry_time_{};

    std::vector<Trade> trades_;
    std::vector<double> equity_curve_;
};

} // namespace backtest
