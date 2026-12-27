// The game's own font as pixels, for the page in the pause menu. VISE reads the font file while the game starts (later its archive is
// closed) and keeps the bytes for the session; they are looked for here and drawn as VISE does it for its UI kit (kit_atlas.cpp and
// swf_raster.cpp in vise/kit are VISE's, MIT, unchanged). Until they are found, and where they aren't, the page is drawn with a font of Windows.
#include <vise/kit_atlas.hpp>

namespace font {
static std::atomic<int> g_state{0}; // 0 not asked, 1 busy, 2 there are letters
static std::atomic<bool> g_stop{false};
static vise::core::KitAtlas g_atlas, g_plain; // the game's, and Windows' own
static std::atomic<const vise::core::KitAtlas*> g_use{nullptr};
static std::thread g_worker;
static std::string g_why, g_news; // news: for the log
static std::mutex g_news_lock;

static bool copy(const void* from, void* to, size_t n)
{
    SIZE_T got = 0; // fails instead of faulting when the memory is gone meanwhile
    return ReadProcessMemory(GetCurrentProcess(), from, to, n, &got) && got == n;
}

static void tell(const std::string& what) { const std::lock_guard<std::mutex> lock(g_news_lock); g_news += (g_news.empty() ? "" : "; ") + what; }
static std::string news() { const std::lock_guard<std::mutex> lock(g_news_lock); return std::exchange(g_news, {}); }

// Letters of Windows, for when the game's own aren't found: its narrow one looks most like them.
static void draw_plain(vise::core::KitAtlas& out)
{
    static const struct { const char* face; const wchar_t* font; int weight; } FACES[] = {{"plain", L"Bahnschrift", 400}, {"bold", L"Bahnschrift", 700}, {"condensed", L"Bahnschrift Condensed", 700}, {"heavy", L"Bahnschrift", 700}};
    constexpr int SIZE = 48;
    out = {};
    out.width = 1024, out.height = 1024;
    out.rgba.assign(size_t(out.width) * out.height * 4, 0);
    const HDC dc = CreateCompatibleDC(nullptr);
    int x = 1, y = 1;
    for (const auto& want : FACES) {
        const HFONT font = CreateFontW(-SIZE, 0, 0, 0, want.weight, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_ONLY_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, want.font);
        const HGDIOBJ before = SelectObject(dc, font);
        TEXTMETRICW all{};
        GetTextMetricsW(dc, &all);
        vise::core::KitFont f;
        f.face = want.face, f.size = SIZE, f.line = all.tmHeight, f.ascent = all.tmAscent, f.descent = all.tmDescent;
        const int high = all.tmHeight;
        std::vector<u8> bits;
        for (u32 code = 32; code < 127; code++) {
            GLYPHMETRICS g{};
            const MAT2 same{{0, 1}, {0, 0}, {0, 0}, {0, 1}};
            const DWORD many = GetGlyphOutlineW(dc, code, GGO_GRAY8_BITMAP, &g, 0, nullptr, &same);
            if (many == GDI_ERROR)
                continue;
            const int w = many ? static_cast<int>(g.gmBlackBoxX) : 1, h = many ? static_cast<int>(g.gmBlackBoxY) : 0, up = many ? all.tmAscent - static_cast<int>(g.gmptGlyphOrigin.y) : 0;
            if (x + w + 1 >= static_cast<int>(out.width))
                x = 1, y += high + 2;
            if (y + high + 1 >= static_cast<int>(out.height))
                break;
            bits.assign(many, 0);
            if (many && GetGlyphOutlineW(dc, code, GGO_GRAY8_BITMAP, &g, many, bits.data(), &same) != GDI_ERROR)
                for (int r = 0; r < h; r++)
                    for (int c = 0; c < w && up + r >= 0 && up + r < high; c++) {
                        u8* const p = out.rgba.data() + (size_t(y + up + r) * out.width + size_t(x + c)) * 4;
                        p[0] = p[1] = p[2] = 255, p[3] = static_cast<u8>(std::min(255, bits[size_t(r) * ((size_t(w) + 3) & ~size_t(3)) + size_t(c)] * 255 / 64));
                    }
            f.glyphs.push_back({code, static_cast<uint16_t>(x), static_cast<uint16_t>(y), static_cast<uint16_t>(w), static_cast<uint16_t>(high), static_cast<int16_t>(many ? g.gmptGlyphOrigin.x : 0), static_cast<int16_t>(g.gmCellIncX)});
            if (code == 'H')
                f.cap_top = up, f.cap = h;
            x += w + 2;
        }
        SelectObject(dc, before), DeleteObject(font);
        out.fonts.push_back(std::move(f));
    }
    DeleteDC(dc);
}

// The Latin one is 0.9 MB, the others over 1.8. Looked for in the memory of the program itself; not in the game's big blocks, and only
// in what is in the computer's memory right now: reading the rest brought gigabytes back from the disk, which made the game stutter.
// A little at a time, with a rest after every 2 MB. Of what is found, `skip` are passed over.
union Page4K { ULONG_PTR flags; struct { ULONG_PTR valid : 1; } is; };
struct Resident { void* at; Page4K how; };
static u64 g_looked = 0;
static bool find(std::vector<u8>& out, int skip)
{
    using Ask = BOOL(WINAPI*)(HANDLE, void*, DWORD);
    static const Ask ask = reinterpret_cast<Ask>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleA("kernel32.dll"), "K32QueryWorkingSetEx")));
    if (!ask)
        return false;
    MEMORY_BASIC_INFORMATION m{};
    constexpr size_t PIECE = 1 << 20, PAGE = 4096;
    static std::vector<u8> piece(PIECE);
    static Resident pages[PIECE / PAGE];
    g_looked = 0;
    u64 rest = 0;
    for (u8* at = nullptr; !g_stop && VirtualQuery(at, &m, sizeof m) == sizeof m; at = static_cast<u8*>(m.BaseAddress) + m.RegionSize) {
        if (m.State != MEM_COMMIT || m.Type != MEM_PRIVATE || (m.Protect != PAGE_READWRITE && m.Protect != PAGE_EXECUTE_READWRITE) || m.RegionSize < 0x40000 || m.RegionSize > 0x20000000)
            continue;
        const u8* const base = static_cast<const u8*>(m.BaseAddress);
        for (size_t from = 0; from < m.RegionSize && !g_stop; from += PIECE) {
            const size_t many = std::min(PIECE, m.RegionSize - from) / PAGE;
            for (size_t i = 0; i < many; i++)
                pages[i] = {const_cast<u8*>(base) + from + i * PAGE, {}};
            if (!ask(GetCurrentProcess(), pages, static_cast<DWORD>(many * sizeof(Resident))))
                continue;
            for (size_t first = 0, last; first < many && !g_stop; first = last) {
                for (last = first; last < many && pages[last].how.is.valid == pages[first].how.is.valid; last++) {}
                const size_t start = first * PAGE, size_here = (last - first) * PAGE;
                if (!pages[first].how.is.valid || !copy(base + from + start, piece.data(), size_here))
                    continue;
                g_looked += size_here, rest += size_here;
                for (size_t i = 0; i + 16 <= size_here; i += 16) {
                    u32 is = 0, size = 0;
                    std::memcpy(&is, piece.data() + i, 4);
                    if ((is & 0xFFFFFF) != 0x584647) // GFX
                        continue;
                    std::memcpy(&size, piece.data() + i + 4, 4);
                    if (size < 0x40000 || size > 0x180000 || from + start + i + size > m.RegionSize || skip-- > 0)
                        continue;
                    out.resize(size);
                    if (copy(base + from + start + i, out.data(), size))
                        return true;
                }
            }
            if (rest >= 2 * PIECE)
                rest = 0, Sleep(1);
        }
    }
    out.clear();
    return false;
}

// Found once, it is kept for the next start (in the folder of Windows for such things), so nothing is looked for again.
static std::wstring kept(const wchar_t* name)
{
    wchar_t folder[MAX_PATH];
    const DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", folder, MAX_PATH);
    if (n == 0 || n >= MAX_PATH)
        return {};
    const std::wstring path = std::wstring(folder) + L"\\Better Crims";
    CreateDirectoryW(path.c_str(), nullptr);
    return path + L"\\" + name;
}
static bool load(const std::wstring& file, std::vector<u8>& out)
{
    FILE* const f = file.empty() ? nullptr : _wfopen(file.c_str(), L"rb");
    if (!f)
        return false;
    out.resize(0x180001);
    out.resize(std::fread(out.data(), 1, out.size(), f));
    std::fclose(f);
    return true;
}
static void keep(const std::wstring& file, const std::vector<u8>& what)
{
    if (FILE* const f = file.empty() ? nullptr : _wfopen(file.c_str(), L"wb")) {
        const bool all = std::fwrite(what.data(), 1, what.size(), f) == what.size();
        if (std::fclose(f) != 0 || !all)
            _wremove(file.c_str());
    }
}

static void work()
{
    std::vector<u8> letters, tries;
    const std::wstring file = kept(L"font.gfx"), none = kept(L"font.none");
    if (load(file, letters) && letters.size() >= 0x40000 && letters.size() <= 0x180000 && std::memcmp(letters.data(), "GFX", 3) == 0 && vise::core::build_kit_atlas(letters, {}, g_atlas, g_why)) {
        g_use = &g_atlas, g_state = 2;
        return tell("ready, the game's, kept from an earlier start");
    }
    draw_plain(g_plain);
    g_use = &g_plain, g_state = 2;
    if (load(none, tries) && tries.size() >= 2)
        return tell("ready, Windows' own: the game's wasn't there the last two times, not looked for again");
    tell("ready, Windows' own for now");
    for (int i = 0; i < 300 && !g_stop; i++) // the game has enough to do at first
        Sleep(100);
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
    const ULONGLONG from = GetTickCount64();
    for (int n = 0; n < 4 && !g_stop; n++) {
        if (!find(letters, n))
            break;
        if (vise::core::build_kit_atlas(letters, {}, g_atlas, g_why)) {
            g_use = &g_atlas;
            keep(file, letters);
            return tell("the game's, " + std::to_string(letters.size()) + " bytes, after " + std::to_string(g_looked >> 20) + " MB in " + std::to_string(GetTickCount64() - from) + " ms, kept for the next start");
        }
    }
    if (g_stop)
        return;
    tries.push_back('x');
    keep(none, tries);
    tell("the game's isn't in " + std::to_string(g_looked >> 20) + " MB, " + std::to_string(GetTickCount64() - from) + " ms: Windows' own it is");
}
static void start()
{
    if (g_state != 0)
        return;
    g_state = 1;
    g_worker = std::thread([] {
        try {
            work();
        } catch (...) {
            tell("something went wrong with the letters");
        }
    });
}
static void stop() { g_stop = true; if (g_worker.joinable()) g_worker.join(); }
} // namespace font
