# The real stores the mod saved ("Save store layouts"), tests/stores/<site>.json, as a table for mod_checks.luau. A new one: copy
# better_crims_layout_<site>.json from the plugin folder into tests/stores. What the numbers are: layout_text in src/layouts.hpp.
import json, math, pathlib

def as_luau(folder=pathlib.Path(__file__).resolve().parent / "stores"):
    out = []
    for file in sorted(f for f in folder.glob("*.json") if "." not in f.stem):
        beside = file.with_suffix(".people.json"); people = json.loads(beside.read_text(encoding="utf-8")) if beside.exists() else {"guards": [], "clerk": []}
        spots = "{ " + ", ".join("{ " + ", ".join(f"{{ {x}, {y} }}" for x, y in one) + " }" for one in people["guards"]) + " }" # every way the game places the guards there
        d = json.loads(file.read_text(encoding="utf-8")); step = d["step"]; zero = d["zero"]
        shut = set() # two neighbouring places with a wall between them: what was hit lies on the line from one to the other
        for w in d["walls"]:
            x, y = (w[0] - zero[0]) / step, (w[1] - zero[1]) / step
            if abs(x - round(x)) < abs(y - round(y)): shut.add((round(x), math.floor(y), round(x), math.floor(y) + 1))
            else: shut.add((math.floor(x), round(y), math.floor(x) + 1, round(y)))
        row = lambda many, form: '"' + " ".join(",".join(form % v if isinstance(v, float) else str(v) for v in one) for one in many) + '"'
        doors = [[int(n[0], 16) >> 32, *n[1:]] for n in d["doors"]] # the first half of its number is enough to tell them apart
        out.append(f'["{file.stem}"] = {{ guards = {spots}, clerk = {{ {", ".join(map(str, people["clerk"]))} }}, step = {step}, zero = {{ {zero[0]}, {zero[1]} }}, things = {row(d["things"], "%.3f")}, doors = {row(doors, "%.3f")}, '
                   f'cells = {row([c[:3] for c in d["cells"]], "%.2f")}, walls = {row([[*w[:5], w[5], w[6]] for w in d["walls"]], "%.2f")}, shut = {row(sorted(shut), "%d")} }}')
    return "STORES = { " + ",\n".join(out) + " }\n"
