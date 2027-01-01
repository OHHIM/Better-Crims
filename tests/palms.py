"""The pause page's palms, without the game: runs load_game_palms of the mod itself on the game's real file, for the plugin folder of
every launcher here. Reads only.   python better-crims-dev\\tests\\palms.py [picture.png] [other host_vise.hpp]
"""
import pathlib, re, struct, subprocess, sys, tempfile, zlib
DEV = pathlib.Path(__file__).resolve().parent.parent
ROOT = DEV.parent.parent
FOLDERS = ["GTAVI-DUMP/native/plugins", "VCRR/bin/plugins", "Tequilla/mods", "vodla/plugins", "Visix/VisixHustler/native/plugins"]
source = pathlib.Path(sys.argv[2]) if len(sys.argv) > 2 else DEV / "src/host_vise.hpp"
code = source.read_text(encoding="utf-8")
function = code[code.index("static void load_game_palms()"):]
function = function[:function.index("\n}\n") + 3]
TEST = r'''
#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <vise/game_backdrop.hpp>
enum { VISE_LOG_INFO, VISE_LOG_WARN };
static std::string g_folder;
static void log_line(const std::string& line, int = VISE_LOG_INFO) { std::puts(line.c_str()); }
namespace patch { static bool get(const void* at, void* to, size_t n) { SIZE_T done = 0; return ReadProcessMemory(GetCurrentProcess(), at, to, n, &done) && done == n; } }
namespace page { static std::vector<unsigned> g_palms; static int g_palms_w, g_palms_h; }
''' + function + r'''
int main(int, char** a)
{
    g_folder = a[1];
    load_game_palms();
    size_t seen = 0;
    for (const unsigned c : page::g_palms)
        seen += (c >> 24) > 127;
    std::printf("%d x %d, %.1f%% of it covered\n", page::g_palms_w, page::g_palms_h, page::g_palms.empty() ? 0 : 100.0 * seen / page::g_palms.size());
    if (FILE* f = std::fopen(a[2], "wb"))
        std::fwrite(page::g_palms.data(), 4, page::g_palms.size(), f), std::fclose(f);
    return page::g_palms.size() == 2048u * 1024u && seen > 20000 && seen < 2048u * 1024u - 20000 ? 0 : 1; // a shape with air around it
}
'''
bad = 0
with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as there:
    there = pathlib.Path(there).resolve()
    (there / "palms.cpp").write_text(TEST, encoding="utf-8")
    subprocess.run([sys.executable, "-m", "ziglang", "c++", "-target", "x86_64-windows-gnu", "-std=c++20", "-O2", "-w", f"-I{DEV / 'vise'}", str(there / "palms.cpp"),
        str(DEV / "vise/game_backdrop.cpp"), "-o", str(there / "palms.exe")], check=True)
    for folder in FOLDERS:
        if (ROOT / folder).is_dir():
            run = subprocess.run([str(there / "palms.exe"), str(ROOT / folder) + "\\", str(there / "raw")], capture_output=True, text=True, cwd=there, timeout=30)
            bad += run.returncode != 0
            print("ok  " if run.returncode == 0 else "FAIL", folder, "|", " | ".join(run.stdout.split("\n")).strip(" |"))
    raw = (there / "raw").read_bytes()
    if len(sys.argv) > 1 and raw: # half as big, on grey
        rows = b"".join(b"\0" + b"".join(bytes(int(raw[i + c] * raw[i + 3] / 255 + 128 * (1 - raw[i + 3] / 255)) for c in range(3)) for i in range(y * 8192, y * 8192 + 8192, 16)) for y in range(0, 1024, 4))
        part = lambda kind, d: struct.pack(">I", len(d)) + kind + d + struct.pack(">I", zlib.crc32(kind + d))
        pathlib.Path(sys.argv[1]).write_bytes(b"\x89PNG\r\n\x1a\n" + part(b"IHDR", struct.pack(">IIBBBBB", 512, 256, 8, 2, 0, 0, 0)) + part(b"IDAT", zlib.compress(rows)) + part(b"IEND", b""))
sys.exit(1 if bad else 0)
