#include "simulator.hpp"

#include <algorithm>
#include <cmath>

namespace backtest {

namespace {

/// Quantities below this are rounding residue, not a position.
constexpr double kFlatEpsilon = 1e-9;

} // namespace

Simulator::Simulator(const SimulatorConfig& config)
    : config_(config)
    , cash_(config.initial_cash)
    , equity_(config.initial_cash) {}

void Simulator::placeOrder(Side side, double quantity) {
    if (!(quantity > kFlatEpsilon)) return; // written this way round to catch NaN too
    pending_order_ = Order{side, quantity};
}

void Simulator::processOrders(const Bar& bar) {
    if (!pending_order_) return;
    const Order order = *pending_order_;
    pending_order_.reset();

    const double direction = order.side == Side::Long ? 1.0 : -1.0;
    // abs() because calendar spreads can trade below zero, where slippage must still hurt.
    const double price = bar.open + direction * config_.slippage * std::abs(bar.open);

    cash_ -= direction * order.quantity * price * config_.multiplier + config_.commission;

    // An order against the position closes it first. Anything left over opens the other way,
    // and the commission is split between the two parts by quantity.
    const bool against_position = position_ * direction < 0;
    const double closing = against_position ? std::min(order.quantity, std::abs(position_)) : 0.0;
    const double opening = order.quantity - closing;
    const double fee_per_unit = config_.commission / order.quantity;

    if (closing > 0) reducePosition(closing, price, fee_per_unit * closing, bar.timestamp);
    if (opening > kFlatEpsilon) {
        increasePosition(direction * opening, price, fee_per_unit * opening, bar.timestamp);
    }
}

void Simulator::increasePosition(double signed_quantity, double price, double fee, Timestamp time) {
    if (position_ == 0) entry_time_ = time;
    const double new_position = position_ + signed_quantity;
    avg_entry_ = (avg_entry_ * position_ + price * signed_quantity) / new_position;
    position_ = new_position;
    entry_fees_ += fee;
}

void Simulator::reducePosition(double quantity, double price, double fee, Timestamp time) {
    const double direction = position_ > 0 ? 1.0 : -1.0;
    const double entry_fee = entry_fees_ * quantity / std::abs(position_);
    const double entry_notional = std::abs(avg_entry_ * quantity * config_.multiplier);

    Trade trade;
    trade.entry_time = entry_time_;
    trade.exit_time = time;
    trade.side = position_ > 0 ? Side::Long : Side::Short;
    trade.quantity = quantity;
    trade.entry_price = avg_entry_;
    trade.exit_price = price;
    trade.pnl = direction * quantity * (price - avg_entry_) * config_.multiplier - entry_fee - fee;
    trade.pnl_pct = entry_notional > 0 ? 100.0 * trade.pnl / entry_notional : 0.0;
    trades_.push_back(trade);

    position_ -= direction * quantity;
    entry_fees_ -= entry_fee;
    if (std::abs(position_) < kFlatEpsilon) {
        position_ = 0;
        avg_entry_ = 0;
        entry_fees_ = 0;
    }
}

void Simulator::updateEquity(const Bar& bar) {
    last_close_ = bar.close;
    equity_ = cash_ + position_ * bar.close * config_.multiplier;
    equity_curve_.push_back(equity_);
}

double Simulator::unrealizedPnl() const {
    if (position_ == 0) return 0;
    return position_ * (last_close_ - avg_entry_) * config_.multiplier - entry_fees_;
}

} // namespace backtest
