"""Builds the mod for a pretend game and runs all checks. No game needed.
   python run_tests.py <luau source folder, built>     (github.com/luau-lang/luau)
"""
import os, pathlib, re, subprocess, sys, tempfile
here = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(here / "tests"))
import stores
luau = pathlib.Path(sys.argv[1])
build = next(p for p in (luau / "b", luau / "build") if p.exists())
checks = (here / "tests/mod_checks.luau").read_text(encoding="utf-8")
bridge = (here / "tests/menu_bridge.luau").read_text(encoding="utf-8")
i = checks.index("\nlocal function start") + 1
MOD = """
function MOD(b)
  local bridge, page = b().new(), nil
  local ok, kit = pcall(KIT); TEST_KIT = if ok then kit else nil; if ok then kit.hud(function() MOD_DRAW() end) end
  TEST_MENU = {
    begin = function(id, title, about) page = bridge:add_menu(id, title, about) end,
    toggle = function(id, label, about, value) page:add_toggle(id, label, about, value, function(on) MOD_MENU(id, on) end) end,
    action = function(id, label, about) page:add_action(id, label, about, function() MOD_MENU(id, true) end) end,
    finish = function() bridge:sync(true) end,
    poll = function() bridge:poll(); if bridge:is_dirty() then bridge:sync(false) end end }
  vise.on_tick(function(dt) MOD_TICK(dt) end); vise.on_unload(function() MOD_UNLOAD() end)
  MOD_START()
end"""
text = "\n".join([stores.as_luau(), checks[checks.index("local J, L"):i], "function BRIDGE() ", re.sub(r"^export type", "type", bridge, flags=re.M), " end", MOD, checks[i:]])
out = pathlib.Path(tempfile.mkdtemp())
(out / "all.luau").write_text(text, encoding="utf-8")
exe = out / "checks"
subprocess.run([os.environ.get("CXX", "g++"), "-std=c++20", "-O1", "-g", "-Wall", "-Wextra", *os.environ.get("CXXFLAGS", "").split(), "-DBETTER_CRIMS_TEST", str(here / "src/better_crims.cpp"),
    f"-I{here / 'vise/kit'}", *(f"-I{luau}/{d}/include" for d in ("VM", "Compiler", "Common")), f"-L{build}", "-lLuau.Compiler", "-lLuau.Ast", "-lLuau.Bytecode", "-lLuau.VM", "-lLuau.Common", "-lpthread", "-o", str(exe)], check=True)
memory = out / "memory" # this one has a pretend game of its own
subprocess.run([os.environ.get("CXX", "g++"), "-std=c++20", "-O1", "-g", "-w", *os.environ.get("CXXFLAGS", "").split(), str(here / "tests/partner_memory.cpp"), f"-I{here / 'vise'}", "-o", str(memory)], check=True)
if subprocess.run([str(memory)]).returncode:
    sys.exit(1)
sys.exit(subprocess.run([str(exe), str(out / "all.luau")]).returncode)
