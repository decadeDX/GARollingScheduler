"""Exercise the orthogonal runner without reading any paper screening cases."""
import csv
import subprocess
import sys
import tempfile
from pathlib import Path


def rows(path):
    with path.open(encoding="utf-8-sig", newline="") as f:
        return list(csv.DictReader(f))


def run(*args, success=True):
    p = subprocess.run([sys.argv[1], *args], cwd=root, capture_output=True)
    assert (p.returncode == 0) == success, (p.stdout, p.stderr)
    return p.stdout


with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    design = root / "论文/GA正交试验设计"
    data = design / "动态数据集"
    data.mkdir(parents=True)
    matrix = design / "GA-L16.csv"
    with matrix.open("w", newline="", encoding="utf-8-sig") as f:
        writer = csv.writer(f)
        writer.writerow(("trial,A,B,C,D,E,gaPopulationSize,gaGenerations,gaCrossoverProbability,"
                         "gaPermutationMutationProbability,gaAssignmentMutationProbability,"
                         "gaEliteRate,gaEliteCount,actualEliteRate,gaTournamentSize,"
                         "defaultBaseline,gaEvaluationsPerCall").split(","))
        for i in range(16):
            x, y = divmod(i, 4)
            a, b, c = (1, 3, 2, 4)[x], y + 1, (x ^ y ^ 2) + 1
            d, e = (x ^ (0, 2, 3, 1)[y]) + 1, (x ^ (0, 3, 1, 2)[y] ^ 2) + 1
            pop, gen = 50*a, (50, 100, 200, 300)[y]
            writer.writerow([i+1, a, b, c, d, e, pop, gen, (5+c)/10, d/20, e/20,
                             .02, a, .02, 3, int(i == 10), pop + gen*(pop-a)])
    (design / "seed-plan.csv").write_text(
        "stage,orderCount,caseNumber,dataSeed,repeat,algorithmSeed\n"
        "screen,1,1,333,1,777\nconfirm,1,1,444,1,888\ntest,1,1,555,1,999\n", encoding="utf-8")
    (data / "index.csv").write_text(
        "stage,orderCount,dataSeed,file\nscreen,1,333,case.csv\n"
        "confirm,1,444,case.csv\ntest,1,555,case.csv\n", encoding="utf-8")
    case = data / "case.csv"
    case.write_text(
        "order_id,product_type,quantity,unit_sale_price,unit_production_cost,"
        "arrival_time,release_time,due_time,processing_time\n"
        "42,3,100,15,8,1,24,48,2\n", encoding="utf-8")
    out = root / "results/orthogonal/screen"
    args = ["--stage", "screen", "--extended"]
    assert b"16" in run(*args, "--check") and not out.exists()
    run(*args)
    raw = out / "raw_results.csv"
    results = rows(raw)
    assert len(results) == 16 and {int(r["trial"]) for r in results} == set(range(1, 17))
    for r in results:
        trial = rows(matrix)[int(r["trial"]) - 1]
        assert all(r[k] == trial[k] for k in "ABCDE")
        assert r["dataSeed"] == "333" and r["algorithmSeed"] == "777"
        p, g, k = int(r["gaPopulationSize"]), int(r["gaGenerations"]), int(r["gaEliteCount"])
        assert k * 50 == p and int(r["gaEvaluations"]) == p + g*(p-k)
        assert float(r["finalProfit"]) == 600 and int(r["lateOrders"]) == 0
        assert float(r["gaMs"]) > 0 and float(r["npsaMs"]) >= 0
    days = rows(out / "daily_results.csv")
    assert len(days) == 48
    assert sum(int(d["optimizedOrders"]) for d in days) == 16
    for d in days:
        if int(d["optimizedOrders"]):
            assert float(d["afterMoveForecast"]) == float(d["afterInsertionForecast"]) == 600
            assert int(d["neighborEvaluations"]) == 2
            assert d["moveImprovements"] == d["insertionRounds"] == d["swapImprovements"] == "0"
        else:
            assert d["afterMoveForecast"] == d["insertionRounds"] == ""
    assert all(float(d["gaMs"]) == 0 for d in days if int(d["optimizedOrders"]) == 0)
    before = raw.read_bytes()
    run(*args, success=False)
    snapshot = out / "inputs.txt"
    saved = snapshot.read_bytes()
    assert b"N-PSA L=12" in saved
    snapshot.write_bytes(saved.replace(b"N-PSA L=12", b"N-PSA L=1"))
    run(*args, "--resume", success=False)
    snapshot.write_bytes(saved)
    run(*args, "--resume")
    assert raw.read_bytes() == before
    last = out / "checkpoints/16.csv"
    last.rename(last.with_suffix(".tmp"))
    assert b"reused 15" in run(*args, "--resume")
    assert len(rows(raw)) == 16 and len(rows(out / "daily_results.csv")) == 48
    before = raw.read_bytes()
    run("--stage", "test", success=False)
    run(*args, "--ga-only", "--resume", success=False)
    run("--stage", "screen")
    run(*args, "--output", "results/ga", "--resume", success=False)
    run("--stage", "screen", "--ga-only", "--resume")
    standalone = rows(root / "results/ga/screen/raw_results.csv")
    assert len(standalone) == 16
    assert all(r["strategy"] == "E2" and r["neighborEvaluations"] == "0" for r in standalone)
    lines = matrix.read_text(encoding="utf-8-sig").splitlines()
    candidates = root / "manual.csv"
    candidates.write_text("\n".join([lines[0], lines[1], lines[11]]) + "\n")
    run("--stage", "confirm", "--params", candidates)
    confirmed = rows(root / "results/ga/confirm/raw_results.csv")
    assert len(confirmed) == 2 and all(r["strategy"] == "E2" for r in confirmed)
    run("--stage", "test", "--params", candidates, "--algorithms", "--check", success=False)
    candidates.write_text("\n".join([lines[0], lines[16]]) + "\n")
    comparison = ["--stage", "test", "--params", candidates]
    run(*comparison, "--algorithms")
    algorithms = rows(root / "results/algorithms/test/raw_results.csv")
    assert {r["strategy"] for r in algorithms} == {"E1", "E2", "E5"}
    assert all(r["trial"] == "16" for r in algorithms)
    assert {r["strategy"]: int(r["gaEvaluations"]) for r in algorithms} == {"E1": 0, "E2": 59000, "E5": 0}
    run("--stage", "screen", "--algorithms", success=False)
    run(*comparison, "--algorithms", "--extended", success=False)
    run(*comparison)
    test = root / "results/ga/test"
    assert {r["strategy"] for r in rows(test/"raw_results.csv")} == {"Fixed","E2"}
    history = rows(test/"generations.csv")
    assert len(history) == 602
    assert all(float(r["best"]) == float(r["mean"]) == 600 for r in history)
    run(*comparison, "--ga-only", "--resume")
    assert history == rows(test/"generations.csv")
    assert len(rows(test/"plans.csv")) == 4
    candidates.write_text(lines[0] + "\n17,4,4,3,4,3,200,300,0.8,0.2,0.15,0.02,4,0.02,3,0,59000\n")
    run(*comparison, "--extended")
    compared = rows(out.parent / "test/raw_results.csv")
    assert {r["strategy"] for r in compared} == {"E1", "E2", "E3", "E4", "E5", "E6"}
    assert all(int(r["gaEvaluations"]) == 0 for r in compared if r["strategy"] in ("E1", "E3", "E5"))
    for r in compared:
        if r["strategy"] in ("E2", "E4", "E6"):
            expected = rows(matrix)[10] if r["strategy"] == "E6" else rows(candidates)[0]
            for k in ("trial", *"ABCDE", "gaPopulationSize", "gaGenerations", "gaCrossoverProbability",
                      "gaPermutationMutationProbability", "gaAssignmentMutationProbability",
                      "gaEliteCount", "gaTournamentSize"):
                assert float(r[k]) == float(expected[k]), (r["strategy"], k, r[k])
            assert r["gaEvaluations"] == expected["gaEvaluationsPerCall"]
    assert lines[11] in (out.parent / "test/inputs.txt").read_text(encoding="utf-8")
    candidates.write_text("\n".join([lines[0], lines[11]]) + "\n")
    assert b"5 simulations" in run(*comparison, "--extended", "--check")
    case.write_text(case.read_text().replace("100,15", "100,16"))
    run(*args, "--resume", success=False)
    assert raw.read_bytes() == before
    matrix.write_text(matrix.read_text(encoding="utf-8-sig").replace("1,1,1,3,1,3,50", "1,4,1,3,1,3,50"))
    run(*args, "--check", success=False)
    matrix.write_text("\n".join(lines) + "\n")
    matrix.write_text(matrix.read_text(encoding="utf-8-sig").replace(",0.02,1,", ",0.02,2,"))
    run(*args, "--check", success=False)
