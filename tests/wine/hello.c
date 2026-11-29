/* A real PE32 GUI test program: no CRT, only Win32 imports. */
typedef unsigned long DWORD;
typedef const char *LPCSTR;
__declspec(dllimport) void __stdcall ExitProcess(DWORD code);
__declspec(dllimport) int __stdcall MessageBoxA(void *hwnd, LPCSTR text, LPCSTR caption, DWORD type);

void __stdcall mainCRTStartup(void)
{
    MessageBoxA(0, "Hello from a PE32 executable running on Kiwi!\n\n"
                   "This window is drawn by the Kiwi Wine user32 shim.",
                "Kiwi Wine - hello.exe", 0x40);
    ExitProcess(0);
}
