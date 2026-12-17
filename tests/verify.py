"""Verify the rolling CSVs from CTest or the locally archived review."""

import collections
import csv
import math
import sys
from pathlib import Path


def rows(folder, name):
    with (folder / (name + ".csv")).open(newline="") as source:
        return list(csv.DictReader(source))


def metrics(folder):
    return [
        {k: v for k, v in r.items() if not k.endswith("_ms")}
        for r in rows(folder, "summary")
    ]


def verify_static(base):
    for name in ("orders", "schedules", "convergence"):
        assert (base / "baseline" / (name + ".csv")).read_bytes() == (
            base / "static" / (name + ".csv")
        ).read_bytes(), name
    assert metrics(base / "baseline") == metrics(base / "static")
    print("Static orders, schedules, convergence and non-timing metrics match.")


def key(r):
    return r["experiment"], r["run"]


def tick(s):
    return round(float(s) * 100)


def triple(r):
    return int(r["line"]), tick(r["start_time"]), tick(r["completion_time"])


def verify_stages(d, curve):
    fields = ("after_move_profit", "after_insertion_profit", "move_improvements",
              "insertion_rounds", "swap_improvements")
    if not curve or not d["experiment"].endswith("_NPSA"):
        assert all(d[f] == "" for f in fields)
        return
    moves, rounds, swaps = (int(d[f]) for f in fields[2:])
    profits = [float(p["forecast_profit"]) for p in curve]
    assert profits == sorted(set(profits))
    assert 0 <= len(profits) - 1 - moves - swaps <= rounds <= 12
    assert float(d["initial_forecast"]) == profits[0]
    assert float(d["after_move_profit"]) == profits[moves]
    assert float(d["after_insertion_profit"]) == profits[-1 - swaps]
    assert float(d["final_forecast"]) == profits[-1]
    assert int(d["neighbor_evaluations"]) >= 2 * int(d["optimized_orders"])


PAPER = {"E1_Global_Greedy", "E2_GA", "E5_Random_NPSA"}
EXTENDED = PAPER | {"E3_Global_Greedy_NPSA", "E4_GA_NPSA"}


def verify_rolling(folder, expected_orders, experiments=EXTENDED, check_stages=False):
    orders = {r["order_id"]: r for r in rows(folder, "orders")}
    assert len(orders) == expected_orders
    for o in orders.values():
        assert max(0, math.ceil(float(o["arrival_time"]) / 24)) * 24 == float(
            o["release_time"]
        )
    byname = collections.defaultdict(list)
    for name in ("schedules", "daily_summary", "daily_schedules", "convergence"):
        for r in rows(folder, name):
            byname[name, key(r)].append(r)
    checked = locked = working = moved = 0
    summary = rows(folder, "summary")
    assert {r["experiment"] for r in summary} == experiments
    for r in summary:
        k = key(r)
        fixed = r["experiment"] == "Fixed"
        last = {}
        for d in byname["daily_summary", k]:
            t = tick(d["time"])
            day = [a for a in byname["daily_schedules", k] if tick(a["time"]) == t]
            assert len(day) == len({a["order_id"] for a in day})
            assert {a["order_id"] for a in day} == {
                i for i, o in orders.items() if tick(o["release_time"]) <= t
            }
            counts = collections.Counter()
            for a in day:
                i = a["order_id"]
                status = "Pending"
                if i in last:
                    m, b, e = last[i]
                    status = (
                        "Completed"
                        if e <= t
                        else "Processing"
                        if b < t
                        else "Scheduled"
                    )
                counts[status] += 1
                assert status == a["status_before"]
                locked_now = status in ("Completed", "Processing") or (fixed and status == "Scheduled")
                assert int(a["frozen"]) == locked_now
                if locked_now:
                    assert last[i] == triple(a)
                    locked += 1
                    working += status == "Processing"
                else:
                    assert triple(a)[1] >= t
                    moved += i in last and last[i] != triple(a)
                last[i] = triple(a)
            assert [
                counts[x] for x in ("Pending", "Scheduled", "Processing", "Completed")
            ] == [
                int(d[x]) for x in ("new_orders", "backlog", "processing", "completed")
            ]
            assert int(d["optimized_orders"]) == counts["Pending"] + (0 if fixed else counts["Scheduled"])
            assert any(tick(a["time"]) == t for a in byname["convergence", k]) == (
                int(d["optimized_orders"]) > 0
            )
            if check_stages:
                verify_stages(d, [a for a in byname["convergence", k] if tick(a["time"]) == t])
        assert counts["Completed"] == len(orders)
        ss = byname["schedules", k]
        assert len(ss) == len(orders) and {a["order_id"] for a in ss} == orders.keys()
        daily = collections.Counter()
        prev = {}
        q = pen = late = 0
        for a in ss:
            i = a["order_id"]
            o = orders[i]
            m, b, e = triple(a)
            n = int(o["quantity"])
            q += n
            assert (
                last[i] == (m, b, e)
                and 1 <= m <= 3
                and b >= tick(o["release_time"])
                and e - b == 2 * n
            )
            assert o["product_type"] == a["product_type"]
            if m in prev:
                end, prod = prev[m]
                assert end <= b and (prod == o["product_type"] or b % 400 == 0)
            prev[m] = (e, o["product_type"])
            assert int(a["late"]) == (e > tick(o["due_time"]))
            if int(a["late"]):
                late += 1
                pen += n * 1.5
            while b < e:
                stop = min(e, (b // 2400 + 1) * 2400)
                daily[m, b // 2400] += stop - b
                b = stop
        wage = sum(
            100 * min(2, b) + 150 * max(0, b - 2)
            for b in [(h + 399) // 400 for h in daily.values()]
        )
        overtime = sum(max(0, h - 800) for h in daily.values()) / 100
        assert (q * 15, q * 8, wage, pen, late, 7 * q - wage - pen, overtime) == tuple(
            float(r[x])
            for x in (
                "revenue",
                "production_cost",
                "labor_cost",
                "penalty",
                "late_orders",
                "final_profit",
                "overtime_hours",
            )
        )
        checked += len(ss)
    print(
        folder,
        len(orders),
        "orders per plan,",
        checked,
        "executions,",
        locked,
        "frozen comparisons including",
        working,
        "active,",
        moved,
        "changed backlog assignments. All passed.",
    )


if __name__ == "__main__":
    if len(sys.argv) == 2:
        base = Path(sys.argv[1])
        verify_rolling(base / "rolling-test" / "dynamic", 30, PAPER, check_stages=True)
        verify_rolling(base / "rolling-test" / "extended", 30, EXTENDED, check_stages=True)
        assert {r["experiment"] for r in metrics(base / "static-test")} == EXTENDED
        stress = base / "stress-test"
        verify_rolling(stress / "dynamic", 90, PAPER, check_stages=True)
        verify_rolling(stress / "compare", 90, {"E2_GA", "Fixed"}, check_stages=True)
        for name in ("summary", "schedules"):
            assert [r for r in rows(stress / "dynamic", name) if r["experiment"] == "E2_GA"] == [
                r for r in rows(stress / "compare", name) if r["experiment"] == "E2_GA"]
        assert any(r["experiment"] == "Fixed" and int(r["backlog"]) > 0
                   for r in rows(stress / "compare", "daily_summary"))
        generated = base / "dataset-test" / "dynamic"
        manifest = rows(generated, "manifest")
        assert len(manifest) == 5
        orders = rows(generated, "dataset_0001")
        assert sorted(orders, key=lambda o: o["order_id"]) == sorted(
            rows(base / "stress-test" / "dynamic", "orders"), key=lambda o: o["order_id"]
        )
        for day, row in enumerate(manifest):
            batch = [o for o in orders if float(o["release_time"]) == day * 24]
            pieces = sum(int(o["quantity"]) for o in batch)
            assert int(row["order_count"]) == len(batch)
            assert int(row["pieces"]) == pieces
            assert math.isclose(float(row["line_hours"]), pieces / 50)
            assert math.isclose(float(row["capacity_ratio"]), pieces / 3600, abs_tol=1e-6)
    else:
        base = (
            Path(__file__).resolve().parents[1]
            / "results"
            / "archive"
            / "rolling-review"
        )
        verify_static(base)
        verify_rolling(base / "rolling" / "dynamic", 30)
        verify_rolling(base / "stress" / "dynamic", 90)
