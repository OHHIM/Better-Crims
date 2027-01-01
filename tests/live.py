# The live page of Better Crims:   python better-crims-dev\tests\live.py      then http://localhost:8766
# Shows the real game from above while you play (better_crims_live.json, the switch "Live map", version 1.12.69 or later), its guard
# orders (crims.log, version 1.12.67 or later) and the checks while they run.
# Only this computer can open it. It reads files and starts the checks, nothing else.
#   --log <file>: another log, --no-browser: don't open the page
import functools, http.server, json, pathlib, re, subprocess, sys, threading, time, urllib.request, webbrowser
from urllib.parse import parse_qs, urlparse
from floor import floor
PORT = 8766
TESTS = pathlib.Path(__file__).resolve().parent; DEV = TESTS.parent; HOME = DEV.parent; GAMES = HOME.parent
STAMP = str(max(p.stat().st_mtime for p in (TESTS / "live.py", TESTS / "floor.py"))) # which page this is: a newer one takes the place of an older one
FEED = DEV / ".live" / "run.jsonl"
PLUGINS = [GAMES / p for p in ("GTAVI-DUMP/native/plugins", "VCRR/bin/plugins", "Tequilla/mods", "Tequilla/plugins", "vodla/plugins")]
MEASURES = {"fire": r"told to fire after ([\d.]+) seconds", "shot": r"a shot of their own after ([\d.]+) seconds", "turn": r"told once more, (\d+) degrees", "off": r"they face (\d+) degrees off"}
own = pathlib.Path(sys.argv[sys.argv.index("--log") + 1]) if "--log" in sys.argv else None

def game_log():
    found = [own] if own else [p / "crims.log" for p in PLUGINS if (p / "crims.log").exists()]
    return max(found, key=lambda p: p.stat().st_mtime) if found else None

seen = {}
def live_map(): # what the mod wrote last; while it is being written, what it was before
    found = [p for p in ([own.parent / "better_crims_live.json"] if own else [f / "better_crims_live.json" for f in PLUGINS]) if p.exists()]
    if not found: return {}
    path = max(found, key=lambda p: p.stat().st_mtime)
    try: seen["map"] = json.loads(path.read_text(encoding="utf-8", errors="replace")); seen["time"] = path.stat().st_mtime
    except (ValueError, OSError): pass
    return {"age": time.time() - seen["time"], "map": seen["map"]} if seen else {}

# The places the map remembers. A wall is kept at once, a thing only when it was in the same spot in three starts of the game: a counter is,
# a trolley isn't. The page never sends vehicles or people. One square of 20 cm is "x,y,floor,low": [height, thing, starts, last start].
PLACES = own.parent / "places.json" if own else FEED.parent / "places.json"; STARTS = 3; places = {}; lock = threading.Lock()
try: places = json.loads(PLACES.read_text(encoding="utf-8"))
except (ValueError, OSError): pass
def spot(key): x, y = key.split(",")[:2]; return int(x) * .2, int(y) * .2
def write_places():
    PLACES.parent.mkdir(exist_ok=True); new = PLACES.with_suffix(".new"); new.write_text(json.dumps(places, separators=(",", ":")), encoding="utf-8"); new.replace(PLACES)
def this_start():
    path = game_log()
    if not path: return ""
    with path.open("rb") as f: return f.readline().decode("utf-8", "replace").strip()
def keep(cells):
    start = this_start(); changed = False
    with lock:
        for key, (height, thing) in cells.items():
            if not re.fullmatch(r"-?\d+,-?\d+,-?\d+,[01]", key): continue
            old = places.get(key)
            if not thing and (not old or old[1]): places[key] = [round(float(height), 2), 0, 1, start]; changed = True
            elif thing and not old: places[key] = [round(float(height), 2), 1, 1, start]; changed = True
            elif thing and old[1] and old[2] < STARTS and old[3] != start: old[2] += 1; old[3] = start; changed = True
        if changed: write_places()
    return {"kept": len(places)}
def near(x, y, far=80):
    with lock: return {k: v[:2] for k, v in places.items() if (not v[1] or v[2] >= STARTS) and abs(spot(k)[0] - x) < far and abs(spot(k)[1] - y) < far}
def forget(x, y):
    with lock:
        for k in [k for k in places if abs(spot(k)[0] - x) < 40 and abs(spot(k)[1] - y) < 40]: del places[k]
        write_places()
    return {"kept": len(places)}

def tail(path, start):
    if not path or not path.exists():
        return {"id": "", "lines": [], "next": 0}
    with path.open("rb") as f:
        name = str(path) + f.readline().decode("utf-8", "replace") # a new start is a new file
        size = f.seek(0, 2)
        f.seek(start if start <= size else 0)
        data = f.read(8_000_000)
    end = data.rfind(b"\n") + 1
    return {"id": name, "lines": data[:end].decode("utf-8", "replace").splitlines(), "next": (start if start <= size else 0) + end}

@functools.lru_cache(maxsize=2)
def measured(stamp): # in the real game, from every saved log since 1.12.57, each line once
    got, seen = {k: [] for k in ("gun", *MEASURES)}, set()
    for path in [*(HOME / "logs").rglob("crims*.log"), *([game_log()] if game_log() else [])]:
        version, fresh = None, False
        for line in path.read_text(encoding="utf-8", errors="replace").splitlines():
            if m := re.search(r"Better Crims (\d+)\.(\d+)\.(\d+)", line):
                version = tuple(map(int, m.groups()))
            if not version or version < (1, 12, 57) or " secure: " not in line:
                continue
            if "secure: ordered" in line:
                fresh = True
            hits = [(k, m[1]) for k, p in MEASURES.items() if (m := re.search(p, line))]
            if m := re.search(r"gun out after ([\d.]+) seconds", line):
                hits, fresh = hits + ([("gun", m[1])] if fresh else []), False
            for k, v in hits:
                if (version, line[:12], k) not in seen:
                    seen.add((version, line[:12], k)); got[k].append(float(v))
    return got

class Page(http.server.BaseHTTPRequestHandler):
    asked = 0 # when a page last wanted the news: tools/check.sh runs the checks for it only while one is open
    def log_message(self, *_): pass
    def answer(self, body, kind="application/json", code=200):
        data = body if isinstance(body, bytes) else json.dumps(body).encode()
        self.send_response(code); self.send_header("Content-Type", kind + "; charset=utf-8"); self.send_header("Content-Length", str(len(data))); self.send_header("Cache-Control", "no-store"); self.end_headers(); self.wfile.write(data)
    def ours(self): # no other website may use it
        return self.headers.get("Host") in (f"localhost:{PORT}", f"127.0.0.1:{PORT}") and self.headers.get("Origin", "http://" + self.headers["Host"]) == "http://" + self.headers["Host"]
    def do_GET(self):
        if not self.ours(): return self.answer({}, code=403)
        url = urlparse(self.path); asked = parse_qs(url.query); start = int(asked.get("from", ["0"])[0])
        if url.path == "/": return self.answer((TESTS / "live.html").read_bytes(), "text/html")
        if url.path == "/who": return self.answer({"stamp": STAMP, "asked": int(time.time() - Page.asked)})
        if url.path == "/tests": Page.asked = time.time()
        if url.path == "/tests": return self.answer({**tail(FEED, start), "quiet": time.time() - FEED.stat().st_mtime if FEED.exists() else 0})
        if url.path == "/game": return self.answer(tail(game_log(), start))
        if url.path == "/map": return self.answer(live_map())
        if url.path == "/places": return self.answer(near(float(asked["x"][0]), float(asked["y"][0])))
        if url.path == "/floor":
            try: return self.answer(floor(int(asked["x"][0]), int(asked["y"][0])))
            except Exception as wrong: print("The floor from the game's files:", wrong); return self.answer({"wrong": str(wrong)})
        if url.path == "/measured": return self.answer(measured(len(list((HOME / "logs").glob("*"))) if (HOME / "logs").exists() else 0))
        self.answer({}, code=404)
    def do_POST(self):
        if not self.ours() or self.path not in ("/run", "/keep", "/forget", "/stop"): return self.answer({}, code=403)
        if self.path == "/stop": self.answer({}); return threading.Thread(target=self.server.shutdown, daemon=True).start()
        if self.path != "/run":
            try: told = json.loads(self.rfile.read(min(int(self.headers.get("Content-Length", 0)), 20_000_000))); return self.answer(keep(told["cells"]) if self.path == "/keep" else forget(float(told["x"]), float(told["y"])))
            except (ValueError, KeyError, TypeError): return self.answer({}, code=400)
        here = TESTS.as_posix(); script = f"/mnt/{here[0].lower()}{here[2:]}/show.py"
        threading.Thread(target=lambda: subprocess.run(["wsl", "python3", script], capture_output=True), daemon=True).start()
        self.answer({"started": True})

class Server(http.server.ThreadingHTTPServer):
    allow_reuse_address = False; daemon_threads = True
if __name__ == "__main__":
    def ask(path, data=None):
        try: return json.loads(urllib.request.urlopen(urllib.request.Request(f"http://localhost:{PORT}{path}", data=data), timeout=3).read())
        except (OSError, ValueError): return {}
    server = None
    for PORT in range(PORT, PORT + 10): # an older page that doesn't stop keeps its number, this one takes the next
        asked = False
        for again in range(10):
            try: server = Server(("127.0.0.1", PORT), Page); break
            except OSError: pass
            stamp = ask("/who").get("stamp")
            if stamp == STAMP or not (stamp or asked): break
            if stamp: ask("/stop", b""); asked = True
            time.sleep(.5)
        if server or stamp == STAMP: break
    address = f"http://localhost:{PORT}"
    if not server: print("It is running already:", address)
    if "--no-browser" not in sys.argv: webbrowser.open(address)
    if server:
        print("Better Crims live page:", address, "\nClose this window to stop it."); server.serve_forever()
