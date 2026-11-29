/* A PE32 console test: WriteFile on the inherited Kiwi terminal. */
typedef unsigned long DWORD;
__declspec(dllimport) DWORD __stdcall GetStdHandle(DWORD which);
__declspec(dllimport) int __stdcall WriteFile(DWORD h, const void *buf, DWORD n,
                                               DWORD *written, void *overlapped);
__declspec(dllimport) void __stdcall ExitProcess(DWORD code);

void __stdcall mainCRTStartup(void)
{
    static const char msg[] = "hello from a PE32 console program on Kiwi\r\n";
    DWORD written = 0;
    WriteFile(GetStdHandle((DWORD)-11), msg, sizeof msg - 1, &written, 0);
    ExitProcess(0);
}
