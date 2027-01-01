# The floor people can walk on, from the game's own files (navmeshes.rpf), for the live map: walls, counters and posts are where it stops,
# about 0.35 m before them. The world is cut in squares of 128 m. Read with vicerpf in WSL once, then kept in .live/floor.
# Only read, never changed. If a square doesn't look as expected, there is an error and the page draws what the mod measured.
#   python better-crims-dev\tests\floor.py -350 1610     what is there
import collections, json, math, pathlib, struct, subprocess, sys, threading
KEPT = pathlib.Path(__file__).resolve().parent.parent / ".live" / "floor"; FORM = 1; SIZE = 128
GAME = pathlib.Path(__file__).resolve().parents[3] / "GTAVI-DUMP" / "navmeshes.rpf"
# Seen in 1.0.2.1: 136 by 180 squares, column after column, 2448 in each of these.
PARTS = "c94af0dc552aaadf 258c39025599ce66 637fb2b2964c4669 9493f92a95a0ec97 05ad8719ed4c6bec b915a5b3890e1c95 e29e046d86006852 40769d470d9caf64 d45a14d626485d47 fd24c6e2cfef086c".split()
lock = threading.Lock()

def in_wsl(path): return f"/mnt/{path.drive[0].lower()}{path.as_posix()[2:]}"
def from_game(x, y):
    part = PARTS[((x - 160) * 180 + y - 179) // 2448]
    script = f'v=~/bc-tools/vicerpf; h=$($v hash name64 "navmesh[{x}][{y}]") && $v cat "{in_wsl(GAME)}/{part}.rpf/$(echo ${{h#0x}} | tr A-F a-f).znv"'
    done = subprocess.run(["wsl", "bash", "-s"], input=script.encode(), capture_output=True, timeout=60)
    if done.returncode or not done.stdout: raise ValueError(done.stderr.decode("utf-8", "replace").strip() or "nothing came out")
    return done.stdout

def decode(d, x, y):
    whole = lambda o: struct.unpack_from("<I", d, o)[0]; place = lambda o: struct.unpack_from("<Q", d, o)[0] & 0xFFFFFFF
    size, low = struct.unpack_from("<3f", d, 0x60), struct.unpack_from("<3f", d, place(0xA0))
    west, south = (x - 256) * SIZE, (y - 256) * SIZE
    if (low[0], low[1], size[0], size[1]) != (west, south, SIZE, SIZE): raise ValueError("another square than asked for")
    def every(o, form):
        head = place(o); parts = place(head + 16); step = struct.calcsize(form); out = []
        for i in range(whole(head + 32)):
            at, count = place(parts + i * 16), whole(parts + i * 16 + 8); out += struct.iter_unpack(form, d[at:at + count * step])
        if len(out) != whole(head + 8): raise ValueError("another form than expected")
        return out
    corners = [tuple(low[k] + c[k] / 65536 * size[k] for k in range(3)) for c in every(0x70, "<3H")]
    order, edges = [i[0] for i in every(0x80, "<H")], every(0x88, "<IHHI")
    levels = collections.defaultdict(lambda: {"floor": [], "line": []}) # by height, in metres
    for shape in every(0x98, "<III6hII12s"):
        n, first = shape[1] & 15, shape[1] >> 4
        if n < 3: continue
        at = [corners[order[first + k]] for k in range(n)]
        if min(c[0] for c in at) < shape[3] - 1 or max(c[0] for c in at) > shape[4] + 1 or min(c[1] for c in at) < shape[5] - 1 or max(c[1] for c in at) > shape[6] + 1: raise ValueError("a shape outside its box")
        level = levels[math.floor(sum(c[2] for c in at) / n)]
        level["floor"].append([round(v, 2) for c in at for v in c[:2]])
        for k in range(n):
            a, b = at[k], at[(k + 1) % n]
            side = any(abs(a[i] - s) < .02 and abs(b[i] - s) < .02 for i, o in ((0, west), (1, south)) for s in (o, o + SIZE)) # goes on in the next square
            if edges[first + k][1] == 0xFFFF and not side: level["line"].append([round(v, 2) for v in (*a[:2], *b[:2])])
    return {"form": FORM, "levels": levels}

def floor(x, y): # as JSON
    if not (160 <= x < 296 and 179 <= y < 359): return b'{"levels":{}}'
    path = KEPT / f"{x}_{y}_{FORM}.json"
    with lock: # one at a time
        if not path.exists():
            text = json.dumps(decode(from_game(x, y), x, y), separators=(",", ":")); KEPT.mkdir(parents=True, exist_ok=True)
            new = path.with_suffix(".new"); new.write_text(text, encoding="utf-8"); new.replace(path)
        return path.read_bytes()

if __name__ == "__main__":
    x, y = (math.floor(float(v) / SIZE) + 256 for v in sys.argv[1:3]); got = json.loads(floor(x, y))["levels"]
    print(f"square {x}, {y}:", ", ".join(f"{len(v['floor'])} shapes at {k} m" for k, v in sorted(got.items(), key=lambda v: int(v[0]))))
