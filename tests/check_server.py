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

        assert b'id="simulate"' in request("/", method="GET")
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
            assert len(result["days"][-1]) == count
            assert all(job[1] == "Completed" for job in result["days"][-1])
            total = result["total"]
            assert total["final_profit"] == (total["revenue"] - total["production_cost"]
                                              - total["labor_cost"] - total["penalty"])
        request("/exit", 204)
        assert server.wait(timeout=5) == 0
    finally:
        if server.poll() is None:
            server.kill()
