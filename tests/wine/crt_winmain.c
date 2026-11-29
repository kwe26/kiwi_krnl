/* Minimal CRT entry for Wine WinMain programs */
int _fltused = 1;
typedef unsigned long DWORD;
__declspec(dllimport) void *__stdcall GetModuleHandleA(const char *);
__declspec(dllimport) void __stdcall ExitProcess(DWORD);
int __stdcall WinMain(void *inst, void *prev, char *cmd, int show);

void __stdcall WinMainCRTStartup(void)
{
    int r = WinMain(GetModuleHandleA(0), 0, "", 1);
    ExitProcess((DWORD)r);
}
