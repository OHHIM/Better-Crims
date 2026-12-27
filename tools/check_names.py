"""Are all game functions the mod calls in the list of real ones? python check_names.py <vi-natives folder> <better_crims.cpp> [more files]
The checks can't tell: their game is made up."""
import glob, os, re, sys
have = {}
for f in glob.glob(os.path.join(sys.argv[1], "natives", "*", "*.md")):
    text = open(f, encoding="utf-8", errors="replace").read()
    names = re.findall(r"^## (\S+)", text, re.M)[:1]
    also = re.search(r"^aliases: (\[.*\])", text, re.M)
    names += re.findall(r'"([^"]+)"', also[1]) if also else []
    for n in names:
        have.setdefault(n, set()).add(os.path.basename(os.path.dirname(f)))
used = {x for f in sys.argv[2:] for x in re.findall(r'"([A-Z]+)::([A-Z0-9_]+)"', open(f, encoding="utf-8").read())}
bad = [(a, b, sorted(have.get(b, []))) for a, b in sorted(used) if a != "VISE" and a not in have.get(b, ())]
for a, b, where in bad:
    print(f"{a}::{b}: " + (f"it is in {where}" if where else "not known"))
print(len(used), "functions,", len(bad), "wrong")
sys.exit(bool(bad))
