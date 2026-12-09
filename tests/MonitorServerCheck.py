"""Run without building or launching the game."""
import importlib.util
import json
import tempfile
import threading
import time
import unittest
from pathlib import Path
from urllib.error import HTTPError
from urllib.request import urlopen

spec = importlib.util.spec_from_file_location("monitor_server", Path(__file__).resolve().parents[1] / "monitor/server.py")
monitor = importlib.util.module_from_spec(spec)
spec.loader.exec_module(monitor)


class MonitorServerCheck(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.path = Path(self.temp.name) / "state.json"

    def tearDown(self):
        self.temp.cleanup()

    def write(self, **changes):
        state = dict(schema_version=1, timestamp_ms=int(time.time() * 1000), counts={}, regions=[], npcs=[], monsters=[])
        state.update(changes)
        self.path.write_text(json.dumps(state, ensure_ascii=False), encoding="utf-8")

    def test_waiting_live_stale(self):
        self.assertEqual(monitor.read_state(self.path)["status"], "waiting")
        self.write(npcs=[{"name": "미라"}])
        live = monitor.read_state(self.path)
        self.assertEqual(live["status"], "live")
        self.assertEqual(live["snapshot"]["npcs"][0]["name"], "미라")
        self.write(timestamp_ms=(time.time() - 10) * 1000)
        self.assertEqual(monitor.read_state(self.path)["status"], "stale")

    def test_invalid_input_and_recovery(self):
        for payload in (b"{", b"\xff", b"[]", b"null"):
            self.path.write_bytes(payload)
            self.assertEqual(monitor.read_state(self.path)["status"], "error")
        for changes in ({"schema_version": 2}, {"npcs": {}}, {"monsters": [None]},
                        {"counts": []}, {"timestamp_ms": float("nan")}, {"timestamp_ms": True},
                        {"timestamp_ms": float("inf")}, {"timestamp_ms": (time.time() + 1000) * 1000},
                        {"activity_events": {}}, {"activity_events": [None]}, {"activity_events": [{}] * 65}):
            self.write(**changes)
            self.assertEqual(monitor.read_state(self.path)["status"], "error", changes)
        self.path.write_bytes(b" " * (monitor.MAX_SNAPSHOT_BYTES + 1))
        self.assertEqual(monitor.read_state(self.path)["status"], "error")
        self.write()
        self.assertEqual(monitor.read_state(self.path)["status"], "live")

    def test_npc_activity_payload(self):
        self.write(npcs=[{"name": "도란", "status": "mining", "inventory": [{"name": "구리 광석", "count": 3}]}],
                   activity_events=[{"sequence": 1, "message": "구리 광석 3개 획득"}])
        data = monitor.read_state(self.path)
        self.assertEqual(data["status"], "live")
        self.assertEqual(data["snapshot"]["npcs"][0]["inventory"][0]["count"], 3)
        self.assertEqual(len(data["snapshot"]["activity_events"]), 1)

    def test_http_routes_json_and_loopback(self):
        self.write(npcs=[{"name": "한글 <script>"}])
        with monitor.make_server(self.path, 0) as server:
            worker = threading.Thread(target=server.serve_forever, daemon=True)
            worker.start()
            base = f"http://127.0.0.1:{server.server_port}"
            try:
                self.assertEqual(server.server_address[0], "127.0.0.1")
                with urlopen(base + "/api/state", timeout=3) as response:
                    self.assertIn("application/json", response.headers["Content-Type"])
                    self.assertEqual(response.headers["Cache-Control"], "no-store")
                    state = json.load(response)
                    self.assertEqual(state["snapshot"]["npcs"][0]["name"], "한글 <script>")
                with urlopen(base + "/", timeout=3) as response:
                    self.assertIn("월드 모니터", response.read().decode("utf-8"))
                for route in ("/../server.py", "/state.json", "/missing"):
                    with self.assertRaises(HTTPError) as error:
                        urlopen(base + route, timeout=3)
                    self.assertEqual(error.exception.code, 404)
            finally:
                server.shutdown()
                worker.join(timeout=3)

    def test_natural_disaster_payload(self):
        disaster = {"kind": "홍수", "phase": "경보·대피", "evacuating": 3, "sheltered": 2}
        self.write(natural_disaster=disaster)
        self.assertEqual(monitor.read_state(self.path)["snapshot"]["natural_disaster"], disaster)
        self.write(natural_disaster=[])
        self.assertEqual(monitor.read_state(self.path)["status"], "error")


if __name__ == "__main__":
    unittest.main(verbosity=2)
