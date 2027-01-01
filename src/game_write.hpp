#pragma once
// Writes into the game's memory, false when it can't be written there.
// WriteProcessMemory first looks through the whole block the place is in: 0.1 ms in one of 64 MB, 0.6 ms in one of 256 MB. In first person
// there are seven writes in every frame. What it does after that, by itself, takes less than 0.001 ms and is as safe.
#include <windows.h>
#include <cstdint>

static bool game_write(uint64_t at, const void* from, size_t size)
{
    using Write = LONG(WINAPI*)(HANDLE, void*, const void*, SIZE_T, SIZE_T*);
    static const Write quick = reinterpret_cast<Write>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleA("ntdll.dll"), "NtWriteVirtualMemory")));
    SIZE_T done = 0;
    if (at >= 0x10000 && quick && quick(GetCurrentProcess(), reinterpret_cast<void*>(at), from, size, &done) >= 0 && done == size)
        return true;
    done = 0;
    return at >= 0x10000 && WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(at), from, size, &done) && done == size;
}
