// A PlayStation controller, read from Windows directly.
//
// VISE gets the controller from the launcher: through SDL3, XInput or the game's own GameInput. A launcher that reads a DualSense by
// itself and has none of those (Darner) leaves it with no controller at all. Then this reads the same reports. It only listens, and
// shares the controller with whoever else has it open.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstddef>

namespace sony {

struct Report { uint16_t buttons = 0; uint8_t l2 = 0, r2 = 0; int16_t lx = 0, ly = 0, rx = 0, ry = 0; }; // buttons as XInput has them

// One report as Windows hands it over, its number first. A DualSense sends 0x01 over a cable, and over Bluetooth 0x31, or a short
// 0x01 that looks like a DualShock 4's until someone asks it for more. A DualShock 4 sends 0x01, over Bluetooth 0x11 once asked.
inline bool parse(const uint8_t* d, size_t size, bool dualsense, Report& out)
{
    const bool cable = size <= 64;
    size_t at = 0;
    bool late = false; // the triggers come after the buttons
    if (size < 10)
        return false;
    if (d[0] == 0x01)
        at = 1, late = !(dualsense && cable);
    else if (d[0] == 0x31 && dualsense)
        at = 2;
    else if (d[0] == 0x11 && !dualsense)
        at = 3, late = true;
    else
        return false;
    if (size < at + 10)
        return false;
    const uint8_t* const p = d + at;
    const uint8_t first = p[late ? 4 : 7], second = p[late ? 5 : 8];
    const auto stick = [](uint8_t v, int way) { return static_cast<int16_t>(std::clamp((v - 128) * 257 * way, -32767, 32767)); };
    out = {};
    out.lx = stick(p[0], 1), out.ly = stick(p[1], -1), out.rx = stick(p[2], 1), out.ry = stick(p[3], -1);
    out.l2 = p[late ? 7 : 4], out.r2 = p[late ? 8 : 5];
    static constexpr uint8_t HAT[8] = {1, 9, 8, 10, 2, 6, 4, 5}; // up 1, down 2, left 4, right 8, clockwise from up
    const uint8_t hat = first & 0xF;
    out.buttons = hat < 8 ? HAT[hat] : 0;
    static constexpr struct { bool second; uint8_t bit; uint16_t is; } MAP[] = {
        {false, 0x10, 0x4000}, {false, 0x20, 0x1000}, {false, 0x40, 0x2000}, {false, 0x80, 0x8000}, // square X, cross A, circle B, triangle Y
        {true, 0x01, 0x0100}, {true, 0x02, 0x0200}, {true, 0x10, 0x0020}, {true, 0x20, 0x0010}, {true, 0x40, 0x0040}, {true, 0x80, 0x0080}}; // L1, R1, create, options, L3, R3
    for (const auto& m : MAP)
        if ((m.second ? second : first) & m.bit)
            out.buttons |= m.is;
    return true;
}

#ifdef _WIN32
class Reader {
public:
    // The newest report, false while there is no such controller. Called from the game's thread and the one that draws.
    bool poll(Report& now, bool& dualsense)
    {
        const std::lock_guard<std::mutex> lock(m_lock);
        if (m_over_and_out)
            return false;
        const ULONGLONG clock = GetTickCount64();
        if (clock == m_asked) // the same for everyone who asks in one go
            return now = m_last, dualsense = m_dualsense, m_any;
        m_asked = clock;
        if (m_file == INVALID_HANDLE_VALUE) {
            if (clock < m_next)
                return false;
            m_next = clock + 2000;
            if (!open())
                return false;
            m_seen = clock;
        }
        for (int i = 0; i < 64; i++) { // Windows keeps the last 32 of them
            DWORD got = 0;
            if (!m_waits) {
                ResetEvent(m_over.hEvent);
                if (!ReadFile(m_file, m_bytes, m_size, nullptr, &m_over) && GetLastError() != ERROR_IO_PENDING) {
                    close();
                    return false;
                }
                m_waits = true;
            }
            if (!GetOverlappedResult(m_file, &m_over, &got, FALSE)) {
                if (GetLastError() == ERROR_IO_INCOMPLETE)
                    break;
                m_waits = false;
                close();
                return false;
            }
            m_waits = false;
            if (parse(m_bytes, got, m_dualsense, m_last))
                m_seen = clock, m_any = true;
        }
        if (clock - m_seen > 3000) { // switched off, or it sends nothing this can read
            close();
            return false;
        }
        now = m_last, dualsense = m_dualsense;
        return m_any;
    }
    void stop() // before this plugin is unloaded
    {
        const std::lock_guard<std::mutex> lock(m_lock);
        m_over_and_out = true;
        close();
    }

private:
    void close()
    {
        if (m_file == INVALID_HANDLE_VALUE)
            return;
        if (m_waits) { // the buffer is Windows' until this is over
            DWORD got = 0;
            CancelIoEx(m_file, &m_over);
            GetOverlappedResult(m_file, &m_over, &got, TRUE);
        }
        CloseHandle(m_file), CloseHandle(m_over.hEvent);
        m_file = INVALID_HANDLE_VALUE, m_over = {}, m_waits = m_any = false, m_last = {};
        log_line("[BC] pad: the PlayStation controller is gone");
    }

    bool open()
    {
        RAWINPUTDEVICELIST list[64];
        UINT many = 64;
        const UINT found = GetRawInputDeviceList(list, &many, sizeof list[0]);
        for (UINT i = 0; found != static_cast<UINT>(-1) && i < found; i++) {
            RID_DEVICE_INFO about{};
            about.cbSize = sizeof about;
            UINT size = sizeof about, length = 512;
            wchar_t path[512] = {};
            if (list[i].dwType != RIM_TYPEHID || GetRawInputDeviceInfoW(list[i].hDevice, RIDI_DEVICEINFO, &about, &size) == static_cast<UINT>(-1))
                continue;
            const DWORD product = about.hid.dwProductId;
            const bool dualsense = product == 0x0CE6 || product == 0x0DF2;
            if (about.hid.dwVendorId != 0x054C || about.hid.usUsagePage != 1 || about.hid.usUsage != 5 || !(dualsense || product == 0x05C4 || product == 0x09CC || product == 0x0BA0))
                continue;
            if (GetRawInputDeviceInfoW(list[i].hDevice, RIDI_DEVICENAME, path, &length) == static_cast<UINT>(-1))
                continue;
            const HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
            if (file == INVALID_HANDLE_VALUE) {
                tell("[BC] pad: a PlayStation controller, but Windows doesn't let the mod read it, error " + std::to_string(GetLastError()));
                continue;
            }
            const DWORD bytes = report_size(file);
            m_over = {};
            m_over.hEvent = bytes ? CreateEventW(nullptr, TRUE, FALSE, nullptr) : nullptr;
            if (!m_over.hEvent) {
                tell("[BC] pad: a PlayStation controller whose reports can't be read, size " + std::to_string(bytes));
                CloseHandle(file);
                continue;
            }
            m_file = file, m_size = bytes, m_dualsense = dualsense;
            log_line(std::string("[BC] pad: ") + (dualsense ? "DualSense" : "DualShock 4") + ", read by the mod itself, reports of " + std::to_string(bytes) + " bytes");
            return true;
        }
        return false;
    }
    static DWORD report_size(HANDLE file)
    {
        const HMODULE hid = LoadLibraryW(L"hid.dll");
        if (!hid)
            return 0;
        const auto get = reinterpret_cast<BOOLEAN(WINAPI*)(HANDLE, void**)>(reinterpret_cast<void*>(GetProcAddress(hid, "HidD_GetPreparsedData")));
        const auto let_go = reinterpret_cast<BOOLEAN(WINAPI*)(void*)>(reinterpret_cast<void*>(GetProcAddress(hid, "HidD_FreePreparsedData")));
        const auto caps = reinterpret_cast<LONG(WINAPI*)(void*, USHORT*)>(reinterpret_cast<void*>(GetProcAddress(hid, "HidP_GetCaps")));
        USHORT about[64] = {}; // usage, page, size of a report that comes in, ...
        void* data = nullptr;
        if (get && let_go && caps && get(file, &data)) {
            caps(data, about);
            let_go(data);
        }
        FreeLibrary(hid);
        return about[2] >= 10 && about[2] <= sizeof m_bytes ? about[2] : 0;
    }
    void tell(const std::string& what)
    {
        if (what != m_told)
            m_told = what, log_line(what);
    }

    std::mutex m_lock;
    HANDLE m_file = INVALID_HANDLE_VALUE;
    OVERLAPPED m_over{};
    uint8_t m_bytes[1024] = {};
    DWORD m_size = 0;
    ULONGLONG m_asked = 0, m_next = 0, m_seen = 0;
    bool m_over_and_out = false, m_waits = false, m_any = false, m_dualsense = true;
    Report m_last;
    std::string m_told;
};
#endif
} // namespace sony
