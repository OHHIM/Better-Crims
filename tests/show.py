# Runs all checks once more in a copy that also writes down where everyone is, and passes it on while it runs, for the page of live.py.
# tools/check.sh starts it by itself. That one decides if a build is good, this one only shows it.
import json, pathlib, re, subprocess, sys, time
import stores
dev = pathlib.Path(__file__).resolve().parent.parent
luau = pathlib.Path.home() / "bc-tools/luau"; out = pathlib.Path("/tmp/better-crims-show"); out.mkdir(exist_ok=True)
live = dev / ".live"; live.mkdir(exist_ok=True); feed = live / "run.jsonl"
if feed.exists() and time.time() - feed.stat().st_mtime < 45 and '"k":"end"' not in feed.read_text(encoding="utf-8")[-400:]:
    sys.exit("already running")
page = feed.open("w", encoding="utf-8", newline="\n")
def send(kind, **more):
    page.write(json.dumps({"k": kind, **more}, separators=(",", ":")) + "\n"); page.flush()
checks = (dev / "tests/mod_checks.luau").read_text(encoding="utf-8")
bridge = (dev / "tests/menu_bridge.luau").read_text(encoding="utf-8")
mod = re.search(r'MOD = """(.*?)"""', (dev / "run_tests.py").read_text(encoding="utf-8"), re.S)[1]
version = re.search(r'VERSION = "([^"]+)"', (dev / "src/better_crims.cpp").read_text(encoding="utf-8"))[1]

def put(old, new):
    global checks
    assert checks.count(old) == 1, (checks.count(old), old)
    checks = checks.replace(old, new)
words = set(re.findall(r'"((?:[^"\\]|\\.)*): " \.\.', checks)) # what a check says, without the values behind it
# a check that fails is shown too, instead of ending the run
put('local function check(ok, what) if not ok then', 'local function check(ok, what) if not ok then print("BAD  " .. what); if true then return end;')
put("  local function go(n) for _ = 1, n do\n    if X.to and not X.stuck", '''  VIS_WAS, VIS_LOG = "", 0
  VIS = function()
    if not X then return end
    local function n(v) return if v then string.format("%.2f", v) else "-" end
    local function f(v) return if v then "1" else "0" end
    if #log < VIS_LOG then VIS_LOG = 0 end
    while VIS_LOG < #log do VIS_LOG += 1; print("VISLOG|" .. NOW_TICK() .. "|" .. string.gsub(tostring(log[VIS_LOG]), "\\n", " ")) end
    local l = X.lit or {}
    local state = table.concat({ f(X.gun), X.fired_at or 0, f(X.down), f(X.locked), X.panel or "-", X.tape or "-", f(l[GUARD]), f(l[SHOPPER]), f(l[THIRD]) }, "|")
    if NOW_TICK() % 3 ~= 0 and state == VIS_WAS then return end
    VIS_WAS = state
    print(table.concat({ "VIS", NOW_TICK(), n(X.x), n(X.y), n(X.guard), n(X.shopper and (X.shop_x or 2)), n(X.third), n(X.me or 0), state }, "|"))
  end
  local function go(n) for _ = 1, n do
    if X.to and not X.stuck''')
put("X.x, X.y = x, X.y + dy / l * s end end\n    run(1 / 30) end end", "X.x, X.y = x, X.y + dy / l * s end end\n    run(1 / 30); VIS() end end")
put('for k, v in o or {} do X[k] = v end; MOD_MENU("rob", false)', '''for k, v in o or {} do X[k] = v end; VIS_LOG = #log; print("VISNEW|" .. (if X.two then "1" else "0") .. "|" .. (if X.narrow then "1" else "0") .. "|" .. (if X.blocked_los then "1" else "0") .. "|" .. (X.group or "")); MOD_MENU("rob", false)''')

send("start", version=version, at=time.time())
i = checks.index("\nlocal function start") + 1
(out / "all.luau").write_text("\n".join([stores.as_luau(), checks[checks.index("local J, L"):i], "function BRIDGE() ", re.sub(r"^export type", "type", bridge, flags=re.M), " end", mod, checks[i:]]), encoding="utf-8")
exe = out / "checks"
if not exe.exists() or exe.stat().st_mtime < max(p.stat().st_mtime for p in (dev / "src").iterdir()):
    send("note", text="Building the mod for the pretend game")
    subprocess.run(["g++", "-std=c++20", "-O1", "-w", "-DBETTER_CRIMS_TEST", str(dev / "src/better_crims.cpp"), f"-I{dev / 'vise/kit'}", *(f"-I{luau}/{d}/include" for d in ("VM", "Compiler", "Common")), f"-L{luau / 'b'}", "-lLuau.Compiler", "-lLuau.Ast", "-lLuau.Bytecode", "-lLuau.VM", "-lLuau.Common", "-lpthread", "-o", str(exe)], check=True)
memory = out / "memory" # has a pretend game of its own
if not memory.exists() or memory.stat().st_mtime < max(p.stat().st_mtime for p in [dev / "tests/partner_memory.cpp", *(dev / "src").iterdir()]):
    subprocess.run(["g++", "-std=c++20", "-O1", "-w", str(dev / "tests/partner_memory.cpp"), f"-I{dev / 'vise'}", "-o", str(memory)], check=True)
send("note", text="Running")

MEASURES = {"fire": r"told to fire after ([\d.]+) seconds", "shot": r"a shot of their own after ([\d.]+) seconds", "turn": r"told once more, (\d+) degrees", "off": r"they face (\d+) degrees off"} # the same as in live.py
got = {k: [] for k in ("gun", *MEASURES)}; fresh = False
now, passed, failed, last = None, 0, 0, ""
num = lambda v: None if v == "-" else float(v)

def close():
    global now
    s, now = now, None
    if not s or not s["f"]:
        return
    jump = max((k for k in range(1, len(s["f"])) if abs(s["f"][k][1] - s["f"][k - 1][1]) > 1), default=0) # where the check puts them
    if jump and s["f"][jump][0] - s["f"][0][0] < 1500:
        s["f"] = s["f"][jump:]
    first = s["f"][0][0]
    s["log"] = [l for l in s["log"] if l[0] >= first and "] track" not in l[1]]
    if s["checks"]:
        send("scene", **s)

def take(line):
    global now, passed, failed, last, fresh
    if line.startswith("VISNEW|"):
        close()
        two, narrow, blocked, group = line.split("|")[1:]
        now = {"two": two == "1", "narrow": narrow == "1", "blocked": blocked == "1", "staff": group == "CIVMALE", "f": [], "log": [], "checks": []}
    elif line.startswith("VISLOG|"):
        _, t, text = line.split("|", 2)
        if now:
            now["log"].append([int(t), text])
        fresh = fresh or "secure: ordered" in text
        if m := re.search(r"gun out after ([\d.]+) seconds", text):
            if fresh: got["gun"].append(float(m[1]))
            fresh = False
        for k, p in MEASURES.items():
            if m := re.search(p, text): got[k].append(float(m[1]))
    elif line.startswith("VIS|"):
        p = line.split("|")[1:]
        if now:
            now["f"].append([int(p[0]), *map(num, p[1:7]), int(p[7]), int(float(p[8])), int(p[9]), int(p[10]), num(p[11]), num(p[12]), int(p[13]), int(p[14]), int(p[15])])
    elif line.startswith(("ok", "BAD  ")):
        ok, what = line.startswith("ok"), line[4:].strip() if line.startswith("BAD") else line[2:].strip()
        said = max((w for w in words if what.startswith(w + ": ")), key=len, default=what)
        passed, failed = passed + ok, failed + (not ok)
        if now and now["f"] and now["f"][-1][0] - now.get("seen", 0) > 0 and len(now["f"]) > 5:
            now["checks"].append([now["f"][-1][0], ok, said])
            send("count", passed=passed, failed=failed)
        else:
            send("check", ok=ok, text=said, passed=passed, failed=failed)
    elif line.strip():
        last = line

code = 0
for command in ([str(memory)], ["stdbuf", "-oL", str(exe), str(out / "all.luau")]):
    run = subprocess.Popen(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace")
    for line in run.stdout:
        take(line.rstrip("\n"))
    code = code or run.wait()
close()
send("end", passed=passed, failed=failed, exit=code, last=last if code else "", got=got, at=time.time())
print(passed, "passed,", failed, "failed, exit", code)
