/* The few Windows CE 6 declarations our apps need (no SDK used). */
#ifndef CE_H
#define CE_H
typedef unsigned char BYTE; typedef unsigned short WORD, WCHAR; typedef unsigned long DWORD, UINT, WPARAM; typedef long LONG, LPARAM, LRESULT; typedef int BOOL;
typedef void *HANDLE, *HWND, *HDC, *HGDIOBJ, *HINSTANCE;
#define TRUE 1
#define FALSE 0
#define NULL ((void *)0)
#define INVALID_HANDLE_VALUE ((HANDLE)-1)
typedef struct { LONG left, top, right, bottom; } RECT;
typedef struct { HWND hwnd; UINT message; WPARAM wParam; LPARAM lParam; DWORD time; LONG x, y; } MSG;
typedef LRESULT (*WNDPROC)(HWND, UINT, WPARAM, LPARAM);
typedef struct { UINT style; WNDPROC proc; int cbCls, cbWnd; HINSTANCE inst; HANDLE icon, cursor, brush; const WCHAR *menu, *name; } WNDCLASSW;
typedef struct { HDC hdc; BOOL erase; RECT rc; BOOL r, u; BYTE res[32]; } PAINTSTRUCT;
typedef struct { LONG h, w, esc, orient, weight; BYTE italic, underline, strike, charset, outp, clip, quality, pitch; WCHAR face[32]; } LOGFONTW;
typedef struct { HANDLE process, thread; DWORD pid, tid; } PROCESS_INFORMATION;
typedef struct { WORD year, month, dow, day, hour, minute, second, ms; } SYSTEMTIME;
BOOL DestroyWindow(HWND); WORD RegisterClassW(const WNDCLASSW *); HWND CreateWindowExW(DWORD, const WCHAR *, const WCHAR *, DWORD, int, int, int, int, HWND, HANDLE, HINSTANCE, void *);
BOOL GetMessageW(MSG *, HWND, UINT, UINT); BOOL TranslateMessage(const MSG *); LONG DispatchMessageW(const MSG *); LRESULT DefWindowProcW(HWND, UINT, WPARAM, LPARAM);
HDC BeginPaint(HWND, PAINTSTRUCT *); BOOL EndPaint(HWND, const PAINTSTRUCT *); int DrawTextW(HDC, const WCHAR *, int, RECT *, UINT); int FillRect(HDC, const RECT *, HANDLE);
HANDLE CreateSolidBrush(DWORD); HANDLE CreatePen(int, int, DWORD); HANDLE CreateFontIndirectW(const LOGFONTW *); HGDIOBJ SelectObject(HDC, HGDIOBJ); BOOL DeleteObject(HGDIOBJ);
BOOL RoundRect(HDC, int, int, int, int, int, int); DWORD SetTextColor(HDC, DWORD); int SetBkMode(HDC, int); HDC CreateCompatibleDC(HDC); HANDLE CreateCompatibleBitmap(HDC, int, int);
BOOL BitBlt(HDC, int, int, int, int, HDC, int, int, DWORD); BOOL DeleteDC(HDC); HDC GetDC(HWND); int ReleaseDC(HWND, HDC); int ExtEscape(HDC, int, int, const void *, int, void *); DWORD GetPixel(HDC, int, int); BOOL ShowWindow(HWND, int); BOOL SetWindowPos(HWND, HWND, int, int, int, int, UINT);
UINT SetTimer(HWND, UINT, UINT, void *); BOOL InvalidateRect(HWND, const RECT *, BOOL); BOOL UpdateWindow(HWND); HWND FindWindowW(const WCHAR *, const WCHAR *);
HWND GetForegroundWindow(void); BOOL SetForegroundWindow(HWND); BOOL IsWindowVisible(HWND); BOOL GetWindowRect(HWND, RECT *); int GetClassNameW(HWND, WCHAR *, int);
int GetWindowTextW(HWND, WCHAR *, int); HWND GetWindow(HWND, UINT); BOOL PostMessageW(HWND, UINT, WPARAM, LPARAM); LRESULT SendMessageTimeout(HWND, UINT, WPARAM, LPARAM, UINT, UINT, DWORD *); DWORD GetWindowThreadProcessId(HWND, DWORD *);
HANDLE CreateFileW(const WCHAR *, DWORD, DWORD, void *, DWORD, DWORD, HANDLE); BOOL WriteFile(HANDLE, const void *, DWORD, DWORD *, void *); BOOL CloseHandle(HANDLE); BOOL DeleteFileW(const WCHAR *);
typedef struct { DWORD attr, time[6], size_high, size, oid; WCHAR name[260]; } FOUND; HANDLE FindFirstFileW(const WCHAR *, FOUND *); BOOL FindNextFileW(HANDLE, FOUND *); BOOL FindClose(HANDLE);
BOOL MoveFileW(const WCHAR *, const WCHAR *); BOOL CopyFileW(const WCHAR *, const WCHAR *, BOOL); BOOL RemoveDirectoryW(const WCHAR *); BOOL CreateDirectoryW(const WCHAR *, void *); BOOL PeekMessageW(MSG *, HWND, UINT, UINT, UINT); void Sleep(DWORD);
DWORD SetFilePointer(HANDLE, LONG, LONG *, DWORD); DWORD GetFileAttributesW(const WCHAR *); DWORD GetTickCount(void); void GetLocalTime(SYSTEMTIME *); DWORD GetLastError(void);
BOOL CreateProcessW(const WCHAR *, const WCHAR *, void *, void *, BOOL, DWORD, void *, const WCHAR *, void *, PROCESS_INFORMATION *); DWORD WaitForSingleObject(HANDLE, DWORD);
HANDLE OpenProcess(DWORD, BOOL, DWORD); BOOL TerminateProcess(HANDLE, UINT); BOOL ReadProcessMemory(HANDLE, const void *, void *, DWORD, DWORD *);
HANDLE CreateFileMappingW(HANDLE, void *, DWORD, DWORD, DWORD, const WCHAR *); void *MapViewOfFile(HANDLE, DWORD, DWORD, DWORD, DWORD); HANDLE CreateMutexW(void *, BOOL, const WCHAR *);
#endif
