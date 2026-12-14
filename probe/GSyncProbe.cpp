// GSyncProbe - prints the G-Sync (variable refresh rate) state of each display, without changing anything.
//
// It only asks the NVIDIA driver for getters (see the ID list below): no setting is written, no window is created
// on screen besides its console, no Direct3D device is opened. The output is also saved to gsync-probe.log next
// to the program.
//
//   GSyncProbe.exe                   one snapshot
//   GSyncProbe.exe --watch [seconds] snapshot, then one line each time the state or the front program changes
//                                    (default 300 s, Ctrl+C stops it)

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define _WIN32_WINNT 0x0A00
#define WINVER 0x0A00

#include <windows.h>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <string>
#include <vector>

#pragma comment(lib, "user32.lib")

#ifndef NVAPI_DLL   // a test build points this at a stand-in DLL
#define NVAPI_DLL L"nvapi64.dll"
#define NVAPI_LOAD_FLAGS LOAD_LIBRARY_SEARCH_SYSTEM32
#endif

// ---------------------------------------------------------------- NVAPI (only what is needed)

typedef unsigned int NvU32;
typedef int NvStatus;
typedef void* NvHandle;

// Every function this program asks the driver for: getters, plus opening and closing a settings session to read
// from it. There is no setter and no NvAPI_DRS_SaveSettings. IDs from NVIDIA's nvapi_interface.h.
enum : NvU32 {
    ID_Initialize = 0x0150e828,
    ID_Unload = 0xd22bdd7e,
    ID_DISP_GetDisplayIdByDisplayName = 0xae457190,
    ID_Disp_GetVRRInfo = 0xdf8fda57,
    ID_DRS_CreateSession = 0x0694d52e,
    ID_DRS_LoadSettings = 0x375dbd6b,
    ID_DRS_GetBaseProfile = 0xda8466a0,
    ID_DRS_GetSetting = 0x73bf8338,
    ID_DRS_DestroySession = 0xdad9cff8,
};

// NV_GET_VRR_INFO (nvapi.h). flags: bit 0 bIsVRREnabled, 1 bIsVRRPossible, 2 bIsVRRRequested,
// 3 bIsVRRIndicatorEnabled, 4 bIsDisplayInVRRMode.
struct VrrInfo {
    NvU32 version;
    NvU32 flags;
    NvU32 reserved[4];
};
static_assert(sizeof(VrrInfo) == 24, "unexpected layout");

// NVDRS_SETTING: a driver setting, as the NVIDIA Control Panel stores it.
struct DrsSetting {
    NvU32 version;
    unsigned short name[2048];
    NvU32 id;
    NvU32 type;
    NvU32 location;
    NvU32 isCurrentPredefined;
    NvU32 isPredefinedValid;
    union Value {
        NvU32 u32;
        unsigned char raw[4100];
    } predefined, current;
};
static_assert(sizeof(DrsSetting) == 12320, "unexpected layout");

static const NvStatus kSettingNotFound = -160;

typedef void* (*QueryInterfaceFn)(NvU32);
typedef NvStatus (*InitFn)();
typedef NvStatus (*DisplayIdFn)(const char*, NvU32*);
typedef NvStatus (*VrrInfoFn)(NvU32, VrrInfo*);
typedef NvStatus (*DrsCreateFn)(NvHandle*);
typedef NvStatus (*DrsSessionFn)(NvHandle);
typedef NvStatus (*DrsProfileFn)(NvHandle, NvHandle*);
// Some driver branches take a fifth argument. Passing it is harmless on x64 when the driver expects four.
typedef NvStatus (*DrsGetSettingFn)(NvHandle, NvHandle, NvU32, DrsSetting*, NvU32*);

static QueryInterfaceFn g_query = nullptr;

template <class Fn> static Fn Nv(NvU32 id) { return reinterpret_cast<Fn>(g_query(id)); }

static const wchar_t* StatusName(NvStatus s) {
    switch (s) {
        case 0:    return L"OK";
        case -1:   return L"generic error";
        case -3:   return L"not implemented by this driver";
        case -5:   return L"invalid argument";
        case -6:   return L"no NVIDIA device";
        case -9:   return L"incompatible structure version";
        case -104: return L"not supported";
        case -160: return L"setting not found";
        default:   return L"error";
    }
}

// ---------------------------------------------------------------- output (console + log file)

static FILE* g_log = nullptr;

static void Out(const wchar_t* fmt, ...) {
    wchar_t line[1024];
    va_list args;
    va_start(args, fmt);
    _vsnwprintf_s(line, _TRUNCATE, fmt, args);
    va_end(args);
    char utf8[4096];
    const int n = WideCharToMultiByte(CP_UTF8, 0, line, -1, utf8, sizeof(utf8), nullptr, nullptr);
    if (n <= 0) return;
    for (FILE* f : { stdout, g_log })
        if (f) {
            fputs(utf8, f);
            fputc('\n', f);
            fflush(f);
        }
}

static void OpenLog() {
    wchar_t path[MAX_PATH * 2];
    const DWORD n = GetModuleFileNameW(nullptr, path, ARRAYSIZE(path));
    std::wstring p(path, n);
    p = p.substr(0, p.find_last_of(L'\\') + 1) + L"gsync-probe.log";
    if (_wfopen_s(&g_log, p.c_str(), L"w") != 0) g_log = nullptr;
}

// ---------------------------------------------------------------- displays

struct Display {
    std::wstring gdi;    // \\.\DISPLAY1
    std::wstring name;   // EDID name
    NvU32 id = 0;        // NVAPI display id
    NvStatus idStatus = -1;
};

static std::vector<Display> ListDisplays() {
    std::vector<Display> out;
    UINT32 np = 0, nm = 0;
    if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &np, &nm) != ERROR_SUCCESS || np == 0) return out;
    std::vector<DISPLAYCONFIG_PATH_INFO> paths(np);
    std::vector<DISPLAYCONFIG_MODE_INFO> modes(nm);
    if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &np, paths.data(), &nm, modes.data(), nullptr) != ERROR_SUCCESS)
        return out;
    paths.resize(np);
    for (const DISPLAYCONFIG_PATH_INFO& p : paths) {
        Display d;
        DISPLAYCONFIG_SOURCE_DEVICE_NAME sn{};
        sn.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME;
        sn.header.size = sizeof(sn);
        sn.header.adapterId = p.sourceInfo.adapterId;
        sn.header.id = p.sourceInfo.id;
        if (DisplayConfigGetDeviceInfo(&sn.header) == ERROR_SUCCESS) d.gdi = sn.viewGdiDeviceName;

        DISPLAYCONFIG_TARGET_DEVICE_NAME tn{};
        tn.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_TARGET_NAME;
        tn.header.size = sizeof(tn);
        tn.header.adapterId = p.targetInfo.adapterId;
        tn.header.id = p.targetInfo.id;
        if (DisplayConfigGetDeviceInfo(&tn.header) == ERROR_SUCCESS) d.name = tn.monitorFriendlyDeviceName;
        if (d.name.empty()) d.name = L"Unnamed monitor";
        out.push_back(d);
    }
    return out;
}

// ---------------------------------------------------------------- reading

static std::wstring FlagsText(NvU32 f) {
    static const wchar_t* kNames[] = { L"enabled", L"possible", L"requested", L"indicator", L"inVrrMode" };
    std::wstring s;
    for (int i = 0; i < 5; ++i) {
        if (i) s += L"  ";
        s += kNames[i];
        s += (f & (1u << i)) ? L"=yes" : L"=no";
    }
    return s;
}

static double g_costMax = 0, g_costSum = 0;
static int g_costCount = 0;

static NvStatus ReadVrr(VrrInfoFn get, NvU32 displayId, NvU32& flags) {
    VrrInfo info{};
    info.version = sizeof(VrrInfo) | (1u << 16);
    LARGE_INTEGER freq, t0, t1;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&t0);
    const NvStatus rc = get(displayId, &info);
    QueryPerformanceCounter(&t1);
    const double ms = 1000.0 * (double)(t1.QuadPart - t0.QuadPart) / (double)freq.QuadPart;
    g_costSum += ms;
    ++g_costCount;
    if (ms > g_costMax) g_costMax = ms;
    flags = rc == 0 ? info.flags : 0;
    return rc;
}

static void PrintGlobalSetting(DrsGetSettingFn get, NvHandle session, NvHandle profile, NvU32 settingId,
                               const wchar_t* label, const wchar_t* const* values, NvU32 count, const wchar_t* unset) {
    static DrsSetting s;   // 12 KB: kept off the stack
    s = DrsSetting{};
    s.version = sizeof(DrsSetting) | (1u << 16);
    NvU32 extra = 0;
    const NvStatus rc = get(session, profile, settingId, &s, &extra);
    if (rc == kSettingNotFound)
        Out(L"  %s: not set, driver default (%s)", label, unset);
    else if (rc != 0)
        Out(L"  %s: unreadable (%s, %d)", label, StatusName(rc), rc);
    else if (s.current.u32 < count)
        Out(L"  %s: %s", label, values[s.current.u32]);
    else
        Out(L"  %s: 0x%08X", label, s.current.u32);
}

// The global G-Sync settings of the NVIDIA Control Panel.
static void PrintGlobalSettings() {
    const auto create = Nv<DrsCreateFn>(ID_DRS_CreateSession);
    const auto load = Nv<DrsSessionFn>(ID_DRS_LoadSettings);
    const auto base = Nv<DrsProfileFn>(ID_DRS_GetBaseProfile);
    const auto get = Nv<DrsGetSettingFn>(ID_DRS_GetSetting);
    const auto destroy = Nv<DrsSessionFn>(ID_DRS_DestroySession);
    Out(L"");
    Out(L"Driver settings (global profile):");
    if (!create || !load || !base || !get || !destroy) {
        Out(L"  not available with this driver");
        return;
    }
    NvHandle session = nullptr, profile = nullptr;
    NvStatus rc = create(&session);
    if (rc != 0) {
        Out(L"  unreadable (%s, %d)", StatusName(rc), rc);
        return;
    }
    rc = load(session);
    if (rc == 0) rc = base(session, &profile);
    if (rc != 0) {
        Out(L"  unreadable (%s, %d)", StatusName(rc), rc);
    } else {
        static const wchar_t* const kMode[] = { L"off", L"fullscreen only", L"fullscreen and windowed" };
        static const wchar_t* const kOnOff[] = { L"disabled", L"enabled" };
        PrintGlobalSetting(get, session, profile, 0x1194F158, L"G-Sync mode", kMode, 3, L"fullscreen only");
        PrintGlobalSetting(get, session, profile, 0x1094F157, L"VRR global feature", kOnOff, 2, L"enabled");
        PrintGlobalSetting(get, session, profile, 0x1094F1F7, L"VRR requested state", kMode, 3, L"fullscreen only");
    }
    destroy(session);
}

// ---------------------------------------------------------------- watching

static volatile bool g_stop = false;

static BOOL WINAPI OnConsoleCtrl(DWORD) {
    g_stop = true;
    return TRUE;
}

static std::wstring FrontProgram() {
    DWORD pid = 0;
    const HWND fg = GetForegroundWindow();
    if (!fg || !GetWindowThreadProcessId(fg, &pid)) return L"(none)";
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) return L"(unreadable)";
    wchar_t path[MAX_PATH * 2];
    DWORD n = ARRAYSIZE(path);
    std::wstring name = L"(unreadable)";
    if (QueryFullProcessImageNameW(h, 0, path, &n)) {
        const wchar_t* slash = wcsrchr(path, L'\\');
        name = slash ? slash + 1 : path;
    }
    CloseHandle(h);
    return name;
}

static void Watch(VrrInfoFn get, const std::vector<Display>& displays, int seconds) {
    SetConsoleCtrlHandler(OnConsoleCtrl, TRUE);
    Out(L"");
    Out(L"Watching for %d s (Ctrl+C stops). Start a game, play a moment, then quit it.", seconds);
    std::wstring last;
    const ULONGLONG start = GetTickCount64();
    while (!g_stop && GetTickCount64() - start < (ULONGLONG)seconds * 1000) {
        std::wstring state = L"front: " + FrontProgram();
        for (const Display& d : displays) {
            if (d.idStatus != 0) continue;
            NvU32 flags = 0;
            const NvStatus rc = ReadVrr(get, d.id, flags);
            state += L"\n      " + d.gdi.substr(d.gdi.find_last_of(L'\\') + 1) + L"  " +
                     (rc == 0 ? FlagsText(flags) : std::wstring(L"unreadable: ") + StatusName(rc));
        }
        if (state != last) {
            SYSTEMTIME t;
            GetLocalTime(&t);
            Out(L"%02d:%02d:%02d  %s", t.wHour, t.wMinute, t.wSecond, state.c_str());
            last = state;
        }
        for (int i = 0; i < 10 && !g_stop; ++i) Sleep(100);
    }
}

// ---------------------------------------------------------------- main

static int Run(int argc, wchar_t** argv) {
    bool watch = false;
    int seconds = 300;
    if (argc > 1) {
        if (wcscmp(argv[1], L"--watch") != 0) {
            Out(L"Usage: GSyncProbe.exe [--watch [seconds]]");
            return 1;
        }
        watch = true;
        if (argc > 2 && _wtoi(argv[2]) > 0) seconds = _wtoi(argv[2]);
    }

    HMODULE dll = LoadLibraryExW(NVAPI_DLL, nullptr, NVAPI_LOAD_FLAGS);
    if (!dll) {
        Out(L"No NVIDIA driver here (%s not found): nothing to read.", NVAPI_DLL);
        return 2;
    }
    g_query = reinterpret_cast<QueryInterfaceFn>(GetProcAddress(dll, "nvapi_QueryInterface"));
    const auto init = g_query ? Nv<InitFn>(ID_Initialize) : nullptr;
    const NvStatus rc = init ? init() : -3;
    if (rc != 0) {
        Out(L"The NVIDIA driver could not be queried (%s, %d).", StatusName(rc), rc);
        return 3;
    }
    const auto unload = Nv<InitFn>(ID_Unload);
    const auto displayId = Nv<DisplayIdFn>(ID_DISP_GetDisplayIdByDisplayName);
    const auto getVrr = Nv<VrrInfoFn>(ID_Disp_GetVRRInfo);
    if (!displayId || !getVrr) {
        Out(L"This driver does not report VRR state (it needs release 525 or later).");
        if (unload) unload();
        return 3;
    }

    std::vector<Display> displays = ListDisplays();
    if (displays.empty()) Out(L"No active display found.");
    for (Display& d : displays) {
        char gdi[64] = {};
        WideCharToMultiByte(CP_ACP, 0, d.gdi.c_str(), -1, gdi, sizeof(gdi) - 1, nullptr, nullptr);
        d.idStatus = displayId(gdi, &d.id);

        DEVMODEW dm{};
        dm.dmSize = sizeof(dm);
        if (!EnumDisplaySettingsW(d.gdi.c_str(), ENUM_CURRENT_SETTINGS, &dm)) dm = DEVMODEW{};
        Out(L"");
        Out(L"%s  (%s)  %lu x %lu @ %lu Hz", d.name.c_str(), d.gdi.c_str(), dm.dmPelsWidth, dm.dmPelsHeight,
            dm.dmDisplayFrequency);
        if (d.idStatus != 0) {
            Out(L"  not driven by an NVIDIA GPU (%s, %d)", StatusName(d.idStatus), d.idStatus);
            continue;
        }
        NvU32 flags = 0;
        const NvStatus vrc = ReadVrr(getVrr, d.id, flags);
        if (vrc != 0)
            Out(L"  VRR state unreadable (%s, %d)", StatusName(vrc), vrc);
        else
            Out(L"  %s  (raw 0x%02X)", FlagsText(flags).c_str(), flags);
    }

    PrintGlobalSettings();
    if (watch) Watch(getVrr, displays, seconds);

    if (g_costCount) {
        Out(L"");
        Out(L"VRR query cost over %d calls: average %.3f ms, worst %.3f ms", g_costCount, g_costSum / g_costCount,
            g_costMax);
    }
    if (unload) unload();
    return 0;
}

int wmain(int argc, wchar_t** argv) {
    const UINT cp = GetConsoleOutputCP();
    SetConsoleOutputCP(CP_UTF8);
    OpenLog();
    const int code = Run(argc, argv);
    if (g_log) fclose(g_log);
    DWORD pids[2];
    if (GetConsoleProcessList(pids, 2) == 1) {   // started by double-click: keep the window open
        puts("\nPress Enter to close.");
        (void)getchar();
    }
    SetConsoleOutputCP(cp);
    return code;
}
