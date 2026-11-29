/* sysinfo.exe - Windows XP console system info (PE32) */
typedef unsigned long DWORD;
struct OSVERSIONINFOA { DWORD sz, maj, min, bld, plat; char csd[128]; };
struct MEMORYSTATUS { DWORD len, load, tot_phys, avail_phys, tot_page, avail_page, tot_virt, avail_virt; };

__declspec(dllimport) void __stdcall ExitProcess(DWORD);
__declspec(dllimport) void *__stdcall GetStdHandle(DWORD);
__declspec(dllimport) int __stdcall WriteFile(void *, const void *, DWORD, DWORD *, void *);
__declspec(dllimport) int __stdcall GetVersionExA(struct OSVERSIONINFOA *);
__declspec(dllimport) int __stdcall GetComputerNameA(char *, DWORD *);
__declspec(dllimport) void __stdcall GlobalMemoryStatus(struct MEMORYSTATUS *);
__declspec(dllimport) DWORD __stdcall GetTickCount(void);
__declspec(dllimport) int __cdecl wsprintfA(char *, const char *, ...);

void __stdcall mainCRTStartup(void)
{
    struct OSVERSIONINFOA os; os.sz = sizeof os; GetVersionExA(&os);
    struct MEMORYSTATUS ms; ms.len = sizeof ms; GlobalMemoryStatus(&ms);
    char host[64] = "KIWI"; DWORD hn = sizeof host; GetComputerNameA(host, &hn);
    char out[512];
    int n = wsprintfA(out,
        "Host Name:         %s\r\n"
        "OS Version:        Microsoft Windows XP %u.%u.%u %s\r\n"
        "Total Physical:    %u MB\r\n"
        "System Up Time:    %u ms\r\n",
        host, (unsigned)os.maj, (unsigned)os.min, (unsigned)os.bld, os.csd,
        (unsigned)(ms.tot_phys / (1024 * 1024)), (unsigned)GetTickCount());
    DWORD w = 0;
    WriteFile(GetStdHandle((DWORD)-11), out, (DWORD)n, &w, 0);
    ExitProcess(0);
}
