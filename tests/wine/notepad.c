/* notepad.exe - Minimal Win32 Notepad (PE32) */
typedef unsigned long DWORD, UINT, WPARAM, LPARAM;
typedef long LRESULT;
typedef void *HWND, *HDC, *HBRUSH;
typedef LRESULT (__stdcall *WNDPROC)(HWND, UINT, WPARAM, LPARAM);
struct WNDCLASSA {
    UINT style; WNDPROC lpfnWndProc; int cbClsExtra, cbWndExtra;
    void *hInstance, *hIcon, *hCursor, *hbrBackground;
    const char *lpszMenuName, *lpszClassName;
};
struct MSG { HWND hwnd; UINT message; WPARAM wParam; LPARAM lParam; DWORD time; long pt_x, pt_y; };

__declspec(dllimport) void __stdcall ExitProcess(DWORD);
__declspec(dllimport) int __stdcall RegisterClassA(const struct WNDCLASSA *);
__declspec(dllimport) HWND __stdcall CreateWindowExA(DWORD, const char *, const char *, DWORD, int, int, int, int, HWND, void *, void *, void *);
__declspec(dllimport) int __stdcall ShowWindow(HWND, int);
__declspec(dllimport) int __stdcall UpdateWindow(HWND);
__declspec(dllimport) int __stdcall GetMessageA(struct MSG *, HWND, UINT, UINT);
__declspec(dllimport) int __stdcall TranslateMessage(const struct MSG *);
__declspec(dllimport) LRESULT __stdcall DispatchMessageA(const struct MSG *);
__declspec(dllimport) LRESULT __stdcall DefWindowProcA(HWND, UINT, WPARAM, LPARAM);
__declspec(dllimport) void __stdcall PostQuitMessage(int);
__declspec(dllimport) HDC __stdcall GetDC(HWND);
__declspec(dllimport) int __stdcall ReleaseDC(HWND, HDC);
__declspec(dllimport) int __stdcall TextOutA(HDC, int, int, const char *, int);
__declspec(dllimport) int __stdcall Rectangle(HDC, int, int, int, int);
__declspec(dllimport) HBRUSH __stdcall CreateSolidBrush(DWORD);
__declspec(dllimport) void *__stdcall SelectObject(HDC, void *);
__declspec(dllimport) DWORD __stdcall SetTextColor(HDC, DWORD);

static char text_buf[256] = "Kiwi Win32 Notepad (XP Compat). Close window to exit.";
static int text_len = 52;

static LRESULT __stdcall WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    (void)lp;
    if (msg == 0x000F) { /* WM_PAINT */
        HDC dc = GetDC(hwnd);
        SelectObject(dc, CreateSolidBrush(0xFFFFFF));
        Rectangle(dc, 0, 0, 520, 340);
        SetTextColor(dc, 0x101010);
        TextOutA(dc, 12, 12, text_buf, text_len);
        ReleaseDC(hwnd, dc);
        return 0;
    }
    if (msg == 0x0100 && wp >= 32 && wp < 127 && text_len < 250) {
        text_buf[text_len++] = (char)wp;
        text_buf[text_len] = 0;
        return 0;
    }
    if (msg == 0x0010 || msg == 0x0002) { PostQuitMessage(0); return 0; }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

void __stdcall mainCRTStartup(void)
{
    struct WNDCLASSA wc = { 0, WndProc, 0, 0, 0, 0, 0, 0, 0, "KiwiNotepad" };
    RegisterClassA(&wc);
    HWND h = CreateWindowExA(0, "KiwiNotepad", "Untitled - Notepad", 0x10CF0000u, 80, 60, 520, 340, 0, 0, 0, 0);
    ShowWindow(h, 1);
    UpdateWindow(h);
    struct MSG msg;
    while (GetMessageA(&msg, 0, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    ExitProcess(0);
}
