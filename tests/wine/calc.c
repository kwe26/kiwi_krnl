/* calc.exe - Minimal Win32 Calculator window (PE32) */
typedef unsigned long DWORD, UINT, WPARAM, LPARAM;
typedef long LRESULT;
typedef void *HWND, *HDC, *HBRUSH;
typedef LRESULT (__stdcall *WNDPROC)(HWND, UINT, WPARAM, LPARAM);
struct WNDCLASSA { UINT style; WNDPROC lpfnWndProc; int a, b; void *c, *d, *e, *f; const char *g, *h; };
struct MSG { HWND hwnd; UINT message; WPARAM wParam; LPARAM lParam; DWORD time; long x, y; };

__declspec(dllimport) void __stdcall ExitProcess(DWORD);
__declspec(dllimport) int __stdcall RegisterClassA(const struct WNDCLASSA *);
__declspec(dllimport) HWND __stdcall CreateWindowExA(DWORD, const char *, const char *, DWORD, int, int, int, int, HWND, void *, void *, void *);
__declspec(dllimport) int __stdcall ShowWindow(HWND, int);
__declspec(dllimport) int __stdcall UpdateWindow(HWND);
__declspec(dllimport) int __stdcall GetMessageA(struct MSG *, HWND, UINT, UINT);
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

static LRESULT __stdcall WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    (void)wp; (void)lp;
    if (msg == 0x000F) {
        HDC dc = GetDC(hwnd);
        SelectObject(dc, CreateSolidBrush(0xECE9D8));
        Rectangle(dc, 0, 0, 260, 300);
        SelectObject(dc, CreateSolidBrush(0xFFFFFF));
        Rectangle(dc, 14, 14, 246, 52);
        SetTextColor(dc, 0x000000);
        TextOutA(dc, 22, 24, "0.", 2);
        const char *keys[4][4] = {{"7","8","9","/"},{"4","5","6","*"},{"1","2","3","-"},{"0",".","=","+"}};
        for (int r = 0; r < 4; r++) for (int c = 0; c < 4; c++) {
            int x = 14 + c * 58, y = 68 + r * 48;
            SelectObject(dc, CreateSolidBrush(0xDFDDD5));
            Rectangle(dc, x, y, x + 50, y + 40);
            TextOutA(dc, x + 20, y + 12, keys[r][c], 1);
        }
        ReleaseDC(hwnd, dc);
        return 0;
    }
    if (msg == 0x0010 || msg == 0x0002) { PostQuitMessage(0); return 0; }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

void __stdcall mainCRTStartup(void)
{
    struct WNDCLASSA wc = { 0, WndProc, 0, 0, 0, 0, 0, 0, 0, "KiwiCalc" };
    RegisterClassA(&wc);
    HWND h = CreateWindowExA(0, "KiwiCalc", "Calculator", 0x10CF0000u, 140, 80, 260, 280, 0, 0, 0, 0);
    ShowWindow(h, 1);
    UpdateWindow(h);
    struct MSG msg;
    while (GetMessageA(&msg, 0, 0, 0) > 0) DispatchMessageA(&msg);
    ExitProcess(0);
}
