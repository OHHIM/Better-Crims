// A write into a big block of memory has to be quick: in first person the mod does seven in every frame.
#include "../src/game_write.hpp"
#include <cstdio>
#include <cstring>

static double now()
{
    LARGE_INTEGER a, f;
    QueryPerformanceCounter(&a), QueryPerformanceFrequency(&f);
    return double(a.QuadPart) / double(f.QuadPart) * 1e6;
}
static int bad = 0;
static void check(bool good, const char* what) { bad += !good, std::printf("%s: %s\n", good ? "good" : "NOT GOOD", what); }

int main()
{
    constexpr size_t SIZE = size_t(256) << 20;
    char* const block = static_cast<char*>(VirtualAlloc(nullptr, SIZE, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    for (size_t i = 0; block && i < SIZE; i += 4096)
        block[i] = 1;
    const float point[3] = {1, 2, 3};
    const auto place = [&](int i) { return reinterpret_cast<uint64_t>(block + (size_t(i) * 7919 * 4096) % (SIZE - 4096) + 64); };
    for (int i = 0; i < 50; i++)
        game_write(place(i), point, 12);
    const double from = now();
    bool all = true;
    for (int i = 0; i < 700; i++)
        all = game_write(place(i), point, 12) && all;
    const double one = (now() - from) / 700;
    char text[96];
    std::snprintf(text, sizeof text, "a write in a block of 256 MB takes %.2f us, at most 10", one);
    check(one <= 10, text);
    check(all && std::memcmp(reinterpret_cast<void*>(place(5)), point, 12) == 0, "and it arrives");
    DWORD was = 0;
    VirtualProtect(block, 4096, PAGE_NOACCESS, &was);
    check(!game_write(reinterpret_cast<uint64_t>(block), point, 12), "memory that can't be touched: says no, no crash");
    check(!game_write(0x12340000, point, 12) && !game_write(8, point, 4), "nothing there: says no, no crash");
    return bad != 0;
}
