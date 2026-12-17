"""Exercise the real desktop service without launching a browser."""
import http.client
import json
import subprocess
import sys
from urllib.parse import urlsplit


with subprocess.Popen([sys.argv[1], "--no-browser"], stdout=subprocess.PIPE, text=True) as server:
    try:
        url = urlsplit(server.stdout.readline().strip())
        assert url.hostname == "127.0.0.1" and url.port

        def request(path, status=200, method="POST", origin=None):
            client = http.client.HTTPConnection(url.hostname, url.port, timeout=30)
            client.request(method, path, headers={"Origin": origin or "http://" + url.netloc})
            response = client.getresponse()
            data = response.read()
            client.close()
            assert response.status == status, (path, response.status, data[:100])
            return data

        page = request("/", method="GET")
        assert b'id="simulate"' in page
        # 论文第 16 组，90 单测试集首条订单流、第一次重复。两组唯一差别是旧单能否重排。
        example = "/simulate?count=90&seed=309001&algorithmSeed=1390011"
        pair = json.loads(request(example))
        assert (pair["dataSeed"], pair["algorithmSeed"], pair["strategy"], pair["trial"]) == (
            309001, 1390011, "GA", 16)
        assert len(pair["orders"]) == 90
        fixed, rolling = pair["fixed"], pair["rolling"]
        assert fixed["days"][0] == rolling["days"][0]
        for day in range(min(len(fixed["days"]), len(rolling["days"]))):
            assert [j[0] for j in fixed["days"][day]] == [j[0] for j in rolling["days"][day]]
        for run in (fixed, rolling):
            prior = {}
            for snapshot in run["days"]:
                for order_id, state, *timing in snapshot:
                    if state in ("Completed", "Processing") or (run is fixed and state == "Scheduled"):
                        assert prior[order_id] == timing
                    prior[order_id] = timing
            assert len(prior) == 90
        assert [j[2:4] for run in (fixed, rolling) for j in run["days"][3] if j[0] == 39] == [
            [2, 84], [1, 72]]
        for run, expected in [(fixed, (99886, 10250, 555, 3)), (rolling, (100023, 10200, 468, 2))]:
            t = run["total"]
            assert (t["final_profit"], t["labor_cost"], t["penalty"], t["late_orders"]) == expected
            assert (t["revenue"], t["production_cost"]) == (237195, 126504)
        for query in ["", "-1", "1.2", "4294967296", "3&algorithmSeed=2"]:
            request("/simulate?count=1&seed=0&algorithmSeed=" + query, 400)
        for query in ["", "count=0&seed=1", "count=301&seed=1", "count=7&seed=-1",
                      "count=8&seed=4294967296", "count=1.5&seed=1", "count=9&seed=2x"]:
            request("/simulate?" + query, 400)
        request("/simulate?count=1&seed=0", 403, origin="https://example.org")
        request("/simulate?count=1&seed=0", 404, method="GET")
        first = request("/simulate?count=30&seed=0")
        other = request("/simulate?count=30&seed=4294967295")
        assert json.loads(first)["orders"] != json.loads(other)["orders"]
        assert first == request("/simulate?count=30&seed=0")
        for count in (1, 90):
            result = json.loads(request(f"/simulate?count={count}&seed=20261207"))
            assert len(result["orders"]) == count
            assert result["algorithmSeed"] == result["dataSeed"] == 20261207
            for strategy in ("fixed", "rolling"):
                run = result[strategy]
                assert len(run["days"][-1]) == count
                assert all(job[1] == "Completed" for job in run["days"][-1])
                total = run["total"]
                assert total["final_profit"] == (total["revenue"] - total["production_cost"]
                                                  - total["labor_cost"] - total["penalty"])
            if count == 1:
                assert result["fixed"] == result["rolling"]
        request("/exit", 204)
        assert server.wait(timeout=5) == 0
    finally:
        if server.poll() is None:
            server.kill()
