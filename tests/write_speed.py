"""Builds and runs write_speed.cpp: how long a write into the game's memory takes. Windows, no game needed."""
import pathlib, subprocess, sys, tempfile
HERE = pathlib.Path(__file__).resolve().parent
with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as folder:
    made = pathlib.Path(folder) / "write_speed.exe"
    subprocess.run([sys.executable, "-m", "ziglang", "c++", "-O2", "-std=c++20", "-target", "x86_64-windows-gnu", str(HERE / "write_speed.cpp"), "-o", str(made)], check=True)
    sys.exit(subprocess.run([str(made)]).returncode)
