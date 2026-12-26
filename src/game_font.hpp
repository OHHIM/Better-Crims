// The game's own font as pixels, for the page in the pause menu. VISE reads the font file while the game starts (later its archive is
// closed) and keeps the bytes for the session; they are looked for here and drawn as VISE does it for its UI kit (kit_atlas.cpp and
// swf_raster.cpp in vise/kit are VISE's, MIT, unchanged). Nothing of it is stored.
#include <vise/kit_atlas.hpp>

namespace font {
static std::atomic<int> g_state{0}; // 0 not asked, 1 being looked for and drawn, 2 ready, 3 no
static std::atomic<bool> g_stop{false};
static vise::core::KitAtlas g_atlas;
static std::thread g_worker;
static std::string g_why;

static bool copy(const void* from, void* to, size_t n)
{
    SIZE_T got = 0; // fails instead of faulting when the memory is gone meanwhile
    return ReadProcessMemory(GetCurrentProcess(), from, to, n, &got) && got == n;
}

// The Latin one is 0.9 MB, the others over 1.8. Looked for in all memory of the program itself, a piece at a time; not in the game's
// big blocks. Of what is found, `skip` are passed over.
static u64 g_looked = 0;
static bool find(std::vector<u8>& out, int skip)
{
    MEMORY_BASIC_INFORMATION m{};
    constexpr size_t PIECE = 1 << 20;
    static std::vector<u8> piece(PIECE);
    g_looked = 0;
    for (u8* at = nullptr; !g_stop && VirtualQuery(at, &m, sizeof m) == sizeof m; at = static_cast<u8*>(m.BaseAddress) + m.RegionSize) {
        if (m.State != MEM_COMMIT || m.Type != MEM_PRIVATE || (m.Protect != PAGE_READWRITE && m.Protect != PAGE_EXECUTE_READWRITE) || m.RegionSize < 0x40000 || m.RegionSize > 0x20000000)
            continue;
        const u8* const base = static_cast<const u8*>(m.BaseAddress);
        for (size_t from = 0; from < m.RegionSize && !g_stop; from += PIECE) {
            const size_t many = std::min(PIECE, m.RegionSize - from);
            if (!copy(base + from, piece.data(), many))
                break;
            g_looked += many;
            for (size_t i = 0; i + 16 <= many; i += 16) {
                u32 is = 0, size = 0;
                std::memcpy(&is, piece.data() + i, 4);
                if ((is & 0xFFFFFF) != 0x584647) // GFX
                    continue;
                std::memcpy(&size, piece.data() + i + 4, 4);
                if (size < 0x40000 || size > 0x180000 || from + i + size > m.RegionSize || skip-- > 0)
                    continue;
                out.resize(size);
                if (copy(base + from + i, out.data(), size))
                    return true;
            }
        }
    }
    out.clear();
    return false;
}

static void start()
{
    if (g_state == 1 || g_state == 2)
        return;
    if (g_worker.joinable())
        g_worker.join();
    g_state = 1;
    g_worker = std::thread([] {
        bool ok = false;
        try {
            const ULONGLONG from = GetTickCount64();
            std::vector<u8> letters;
            for (int n = 0; n < 4 && !ok && !g_stop; n++) {
                if (!find(letters, n)) {
                    g_why = std::to_string(n) + " that could be it in " + std::to_string(g_looked >> 20) + " MB, " + std::to_string(GetTickCount64() - from) + " ms" + (n ? ", but " + g_why : "");
                    break;
                }
                const ULONGLONG found = GetTickCount64();
                ok = vise::core::build_kit_atlas(letters, {}, g_atlas, g_why);
                if (ok)
                    g_why = std::to_string(letters.size()) + " bytes, number " + std::to_string(n + 1) + ", found in " + std::to_string(found - from) + " ms after " + std::to_string(g_looked >> 20) + " MB, drawn in " + std::to_string(GetTickCount64() - found);
            }
        } catch (...) {
            g_why = "it could not be drawn";
        }
        g_state = ok ? 2 : 3;
    });
}
static void stop() { g_stop = true; if (g_worker.joinable()) g_worker.join(); }
} // namespace font
