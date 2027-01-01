"""Builds better_crims.asi. Needs Python and: pip install ziglang"""
import pathlib, subprocess, sys
here = pathlib.Path(__file__).resolve().parent
out = here / "better_crims.asi"
dll = here / "better_crims.dll" # by its name the linker knows what to make
subprocess.run([sys.executable, "-m", "ziglang", "c++", "-target", "x86_64-windows-gnu", "-std=c++20", "-O2", "-s", "-shared", "-Wall", "-Wextra",
    f"-I{here / 'vise'}", f"-I{here / 'vise/kit'}", str(here / "src/better_crims.cpp"), str(here / "vise/input_pad.cpp"), str(here / "vise/sony_pad.cpp"), str(here / "vise/game_backdrop.cpp"), *(str(here / "vise/kit" / f) for f in ("kit_atlas.cpp", "swf_raster.cpp")), "-luser32", "-lgdi32", "-o", str(dll)], check=True)
dll.replace(out)
for extra in ("better_crims.lib", "better_crims.pdb"):
    (here / extra).unlink(missing_ok=True)
print(out, out.stat().st_size, "bytes")
