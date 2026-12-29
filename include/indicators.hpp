#pragma once

#include "bar.hpp"

#include <cstddef>
#include <span>
#include <stdexcept>
#include <vector>

namespace backtest {

/// Simple moving average of the last `period` values. Each update is O(1).
class RollingMean {
public:
    explicit RollingMean(int period) {
        if (period < 1) throw std::invalid_argument("moving average period must be at least 1");
        window_.resize(static_cast<std::size_t>(period));
    }

    void push(double value) {
        sum_ += value - window_[next_];
        window_[next_] = value;
        next_ = (next_ + 1) % window_.size();
        if (count_ < window_.size()) ++count_;
    }

    /// True once `period` values have been pushed. value() is meaningless before that.
    bool ready() const { return count_ == window_.size(); }

    double value() const { return sum_ / static_cast<double>(window_.size()); }

private:
    std::vector<double> window_; // ring buffer
    std::size_t next_{0};
    std::size_t count_{0};
    double sum_{0};
};

/// y = intercept + slope * x
struct Line {
    double slope{0};
    double intercept{0};

    double at(double x) const { return intercept + slope * x; }
};

/// Least-squares line through one field of the bars, with x = 0, 1, 2, ...
/// Example: fitLine(bars.last(20), &Bar::high)
inline Line fitLine(std::span<const Bar> bars, double Bar::* field) {
    if (bars.empty()) return {};
    const auto n = static_cast<double>(bars.size());
    double sum_x = 0, sum_y = 0, sum_xy = 0, sum_xx = 0;
    for (std::size_t i = 0; i < bars.size(); ++i) {
        const auto x = static_cast<double>(i);
        const double y = bars[i].*field;
        sum_x += x;
        sum_y += y;
        sum_xy += x * y;
        sum_xx += x * x;
    }
    const double denominator = n * sum_xx - sum_x * sum_x;
    if (denominator == 0) return {0, sum_y / n}; // a single point
    const double slope = (n * sum_xy - sum_x * sum_y) / denominator;
    return {slope, (sum_y - slope * sum_x) / n};
}

} // namespace backtest
