#!/usr/bin/env python3
"""Write data/sample_ohlc.csv: eight weeks of made-up 1-minute bars.

The prices come from a seeded random walk, not a market, so the file can be shared freely and
regenerated exactly. It exists to exercise the engine. Results on it say nothing about whether
a strategy works.

Usage: python3 tools/generate_sample_data.py
"""

import datetime as dt
import math
import random
from pathlib import Path

SEED = 42
FIRST_DAY = dt.date(2026, 2, 2)
TRADING_DAYS = 40  # crosses the US clock change on 8 March 2026
MINUTES_PER_SESSION = 390  # 09:30 to 16:00 in New York
START_PRICE = 5000.0
TICK = 0.25
STEPS_PER_MINUTE = 6

DAILY_VOLATILITY = 0.010
OVERNIGHT_VOLATILITY = 0.003
DAILY_DRIFT_VOLATILITY = 0.006  # each day leans one way, so there are trends to find


def session_open_utc(day: dt.date) -> dt.datetime:
    """09:30 New York time, which is 14:30 UTC in winter and 13:30 UTC in summer."""
    hour = 13 if day >= dt.date(2026, 3, 8) else 14
    return dt.datetime.combine(day, dt.time(hour, 30))


def activity(minute: int) -> float:
    """U-shaped day: busy at the open and close, quiet around lunch. Averages about 1."""
    x = 2 * minute / (MINUTES_PER_SESSION - 1) - 1
    return 0.6 + 1.2 * x * x


def main() -> None:
    rng = random.Random(SEED)
    step_volatility = DAILY_VOLATILITY / math.sqrt(MINUTES_PER_SESSION * STEPS_PER_MINUTE)
    to_tick = lambda price: round(price / TICK) * TICK

    rows = ["timestamp,open,high,low,close,volume"]
    price = START_PRICE
    day = FIRST_DAY
    for _ in range(TRADING_DAYS):
        drift = rng.gauss(0, DAILY_DRIFT_VOLATILITY) / (MINUTES_PER_SESSION * STEPS_PER_MINUTE)
        for minute in range(MINUTES_PER_SESSION):
            scale = activity(minute)
            path = [price]
            for _ in range(STEPS_PER_MINUTE):
                path.append(path[-1] * math.exp(drift + rng.gauss(0, step_volatility * scale)))
            price = path[-1]
            time = session_open_utc(day) + dt.timedelta(minutes=minute)
            volume = int(900 * scale * rng.uniform(0.5, 1.5))
            prices = (path[0], max(path), min(path), path[-1])
            rows.append(
                f"{time:%Y-%m-%dT%H:%MZ},"
                + ",".join(f"{to_tick(p):.2f}" for p in prices)
                + f",{volume}"
            )
        price *= math.exp(rng.gauss(0, OVERNIGHT_VOLATILITY))
        day += dt.timedelta(days=3 if day.weekday() == 4 else 1)

    path = Path(__file__).resolve().parent.parent / "data" / "sample_ohlc.csv"
    path.parent.mkdir(exist_ok=True)
    path.write_text("\n".join(rows) + "\n", newline="\n")
    print(f"wrote {len(rows) - 1} bars to {path}")


if __name__ == "__main__":
    main()
