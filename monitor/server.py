"""Local, read-only JSON relay for the Greenwake monitoring window (Python 3.9+)."""
import argparse
import json
import tempfile
import time
import webbrowser
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import urlsplit

DEFAULT_SNAPSHOT = Path(tempfile.gettempdir()) / "GreenwakeMonitor" / "state.json"
MAX_SNAPSHOT_BYTES = 4 * 1024 * 1024


def reject_constant(value):
    raise ValueError(f"non-finite JSON number: {value}")


def read_state(path):
    try:
        with Path(path).open("rb") as source:
            payload = source.read(MAX_SNAPSHOT_BYTES + 1)
        if len(payload) > MAX_SNAPSHOT_BYTES:
            raise ValueError("snapshot too large")
        state = json.loads(payload, parse_constant=reject_constant)
        if not isinstance(state, dict) or state.get("schema_version") != 1:
            raise ValueError("unsupported schema")
        stamp = state.get("timestamp_ms")
        if type(stamp) not in (int, float) or not 0 < stamp <= (time.time() + 60) * 1000:
            raise ValueError("invalid timestamp")
        if not isinstance(state.get("counts"), dict):
            raise ValueError("invalid counts")
        for key in ("regions", "npcs", "monsters"):
            if not isinstance(state.get(key), list) or not all(isinstance(row, dict) for row in state[key]):
                raise ValueError("invalid rows")
        events = state.get("activity_events", [])
        if not isinstance(events, list) or len(events) > 64 or not all(isinstance(row, dict) for row in events):
            raise ValueError("invalid NPC activity events")
        animals = state.get("animals", [])
        if not isinstance(animals, list) or not all(isinstance(row, dict) for row in animals):
            raise ValueError("invalid animals")
        if "adventure" in state and not isinstance(state["adventure"], dict):
            raise ValueError("invalid adventure progress")
        if "natural_disaster" in state and not isinstance(state["natural_disaster"], dict):
            raise ValueError("invalid natural disaster")
        age = max(0, time.time() - stamp / 1000)
        return {"status": "live" if age <= 5 else "stale", "age_seconds": round(age, 1), "snapshot": state}
    except FileNotFoundError:
        return {"status": "waiting", "message": "게임 상태를 기다리는 중입니다. 변경된 게임을 실행하세요.", "snapshot": None}
    except (OSError, ValueError, UnicodeError, RecursionError):
        return {"status": "error", "message": "상태 JSON을 읽을 수 없습니다. 다음 갱신 때 재시도합니다.", "snapshot": None}


def make_server(snapshot=DEFAULT_SNAPSHOT, port=8765):
    page = Path(__file__).with_name("index.html").read_bytes()

    class Handler(BaseHTTPRequestHandler):
        def do_GET(self):
            route = urlsplit(self.path).path
            if route == "/api/state":
                body = json.dumps(read_state(snapshot), ensure_ascii=False, allow_nan=False).encode("utf-8")
                content_type = "application/json; charset=utf-8"
            elif route in ("/", "/index.html"):
                body, content_type = page, "text/html; charset=utf-8"
            else:
                self.send_error(404)
                return
            self.send_response(200)
            self.send_header("Content-Type", content_type)
            self.send_header("Content-Length", str(len(body)))
            self.send_header("Cache-Control", "no-store")
            self.send_header("X-Content-Type-Options", "nosniff")
            self.send_header("Content-Security-Policy", "default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; connect-src 'self'; frame-ancestors 'none'")
            self.end_headers()
            self.wfile.write(body)

        def log_message(self, *_args):
            pass

    return ThreadingHTTPServer(("127.0.0.1", port), Handler)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", type=int, default=8765)
    parser.add_argument("--snapshot", type=Path, default=DEFAULT_SNAPSHOT)
    parser.add_argument("--no-browser", action="store_true")
    args = parser.parse_args()
    if not 1 <= args.port <= 65535:
        parser.error("port must be between 1 and 65535")
    try:
        server = make_server(args.snapshot, args.port)
    except OSError as error:
        parser.exit(1, f"Cannot start monitor: {error}\n")
    url = f"http://127.0.0.1:{server.server_port}/"
    print(f"Greenwake monitor: {url}\nJSON source: {args.snapshot}\nStop: Ctrl+C", flush=True)
    if not args.no_browser:
        webbrowser.open_new(url)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        server.server_close()


if __name__ == "__main__":
    main()
