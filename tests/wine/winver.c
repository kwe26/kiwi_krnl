/* winver.exe - Windows XP About dialog (PE32) */
typedef unsigned long DWORD;
typedef const char *LPCSTR;
struct OSVERSIONINFOA {
    DWORD dwOSVersionInfoSize, dwMajorVersion, dwMinorVersion, dwBuildNumber, dwPlatformId;
    char szCSDVersion[128];
};
struct MEMORYSTATUS {
    DWORD dwLength, dwMemoryLoad, dwTotalPhys, dwAvailPhys, dwTotalPageFile, dwAvailPageFile, dwTotalVirtual, dwAvailVirtual;
};
__declspec(dllimport) void __stdcall ExitProcess(DWORD code);
__declspec(dllimport) int __stdcall GetVersionExA(struct OSVERSIONINFOA *v);
__declspec(dllimport) void __stdcall GlobalMemoryStatus(struct MEMORYSTATUS *m);
__declspec(dllimport) int __stdcall MessageBoxA(void *hwnd, LPCSTR text, LPCSTR caption, DWORD type);
__declspec(dllimport) int __cdecl wsprintfA(char *out, LPCSTR fmt, ...);

void __stdcall mainCRTStartup(void)
{
    struct OSVERSIONINFOA os;
    struct MEMORYSTATUS ms;
    char buf[512];
    os.dwOSVersionInfoSize = sizeof os;
    GetVersionExA(&os);
    ms.dwLength = sizeof ms;
    GlobalMemoryStatus(&ms);
    wsprintfA(buf,
        "Microsoft Windows XP (Kiwi Wine Compatibility Layer)\n"
        "Version %u.%u (Build %u: %s)\n\n"
        "Physical memory available to Windows: %u KB",
        (unsigned)os.dwMajorVersion, (unsigned)os.dwMinorVersion,
        (unsigned)os.dwBuildNumber, os.szCSDVersion,
        (unsigned)(ms.dwTotalPhys / 1024));
    MessageBoxA(0, buf, "About Windows", 0x40);
    ExitProcess(0);
}
