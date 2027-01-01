/* The Windows CE 6 declarations the Android Auto service needs (no Microsoft SDK used). GPL-3.0. */
#ifndef FAST_WINDOWS_H
#define FAST_WINDOWS_H
#include <stddef.h>
typedef unsigned char BYTE; typedef unsigned short WORD, WCHAR; typedef unsigned long DWORD, UINT, WPARAM, MMRESULT; typedef long LONG, LPARAM; typedef int BOOL; typedef char *LPSTR; typedef BYTE *LPBYTE;
typedef void *HANDLE, *HWND, *HKEY, *HMODULE, *HWAVEOUT, *HWAVEIN; typedef void (*FARPROC)(void);
#define WINAPI
#define TRUE 1
#define FALSE 0
#define MAX_PATH 260
#define INVALID_HANDLE_VALUE ((HANDLE)-1)
#define HKEY_LOCAL_MACHINE ((HKEY)0x80000002UL)
#define REG_SZ 1
#define REG_DWORD 4
#define ERROR_FILE_NOT_FOUND 2
#define ERROR_NO_MORE_ITEMS 259
#define GENERIC_READ 0x80000000UL
#define GENERIC_WRITE 0x40000000UL
#define FILE_SHARE_READ 1
#define FILE_SHARE_WRITE 2
#define CREATE_NEW 1
#define CREATE_ALWAYS 2
#define OPEN_EXISTING 3
#define FILE_END 2
#define FILE_ATTRIBUTE_NORMAL 128
#define PAGE_READWRITE 4
#define FILE_MAP_WRITE 2
#define FILE_MAP_READ 4
#define WAIT_OBJECT_0 0
#define THREAD_PRIORITY_HIGHEST 1
#define THREAD_PRIORITY_NORMAL 3
#define WAVE_FORMAT_PCM 1
#define CALLBACK_NULL 0
#define WHDR_DONE 1
typedef struct { DWORD LowPart; LONG HighPart; } LARGE_INTEGER;
typedef struct { DWORD lo, hi; } FILETIME;
typedef struct { WORD wYear, wMonth, wDayOfWeek, wDay, wHour, wMinute, wSecond, wMilliseconds; } SYSTEMTIME;
typedef struct { HANDLE hProcess, hThread; DWORD pid, tid; } PROCESS_INFORMATION;
typedef struct { WORD wFormatTag, nChannels; DWORD nSamplesPerSec, nAvgBytesPerSec; WORD nBlockAlign, wBitsPerSample, cbSize; } __attribute__((packed, aligned(4))) WAVEFORMATEX;
typedef struct { LPSTR lpData; DWORD dwBufferLength, dwBytesRecorded, dwUser, dwFlags, dwLoops; void *lpNext; DWORD reserved; } WAVEHDR;
typedef struct { WORD wMid, wPid; DWORD vDriverVersion; WCHAR szPname[32]; DWORD dwFormats; WORD wChannels, wReserved1; DWORD dwSupport; } WAVEOUTCAPS;
_Static_assert(sizeof(DWORD) == 4 && sizeof(WCHAR) == 2 && sizeof(void *) == 4 && sizeof(WAVEHDR) == 32 && offsetof(WAVEFORMATEX, cbSize) == 16 && sizeof(WAVEOUTCAPS) == 84, "CE structures");
HANDLE CreateFileW(const WCHAR *, DWORD, DWORD, void *, DWORD, DWORD, HANDLE); BOOL ReadFile(HANDLE, void *, DWORD, DWORD *, void *); BOOL WriteFile(HANDLE, const void *, DWORD, DWORD *, void *);
BOOL FlushFileBuffers(HANDLE); DWORD SetFilePointer(HANDLE, LONG, LONG *, DWORD); DWORD GetFileSize(HANDLE, DWORD *); BOOL CloseHandle(HANDLE); BOOL DeleteFileW(const WCHAR *); BOOL MoveFileW(const WCHAR *, const WCHAR *);
DWORD GetFileAttributesW(const WCHAR *); DWORD GetLastError(void); DWORD GetTickCount(void); void Sleep(DWORD); BOOL QueryPerformanceCounter(LARGE_INTEGER *); BOOL QueryPerformanceFrequency(LARGE_INTEGER *);
void GetSystemTime(SYSTEMTIME *); BOOL SetSystemTime(const SYSTEMTIME *); BOOL DeviceIoControl(HANDLE, DWORD, void *, DWORD, void *, DWORD, DWORD *, void *);
LONG RegOpenKeyExW(HKEY, const WCHAR *, DWORD, DWORD, HKEY *); LONG RegCreateKeyExW(HKEY, const WCHAR *, DWORD, WCHAR *, DWORD, DWORD, void *, HKEY *, DWORD *); LONG RegEnumKeyExW(HKEY, DWORD, WCHAR *, DWORD *, DWORD *, WCHAR *, DWORD *, FILETIME *);
LONG RegQueryValueExW(HKEY, const WCHAR *, DWORD *, DWORD *, LPBYTE, DWORD *); LONG RegSetValueExW(HKEY, const WCHAR *, DWORD, DWORD, const BYTE *, DWORD); LONG RegCloseKey(HKEY); HANDLE ActivateDeviceEx(const WCHAR *, const void *, DWORD, void *);
HMODULE LoadLibraryW(const WCHAR *); FARPROC GetProcAddressW(HMODULE, const WCHAR *); DWORD GetModuleFileNameW(HMODULE, WCHAR *, DWORD);
BOOL CreateProcessW(const WCHAR *, const WCHAR *, void *, void *, BOOL, DWORD, void *, const WCHAR *, void *, PROCESS_INFORMATION *); BOOL TerminateProcess(HANDLE, UINT); BOOL GetExitCodeProcess(HANDLE, DWORD *); DWORD WaitForSingleObject(HANDLE, DWORD); BOOL SetThreadPriority(HANDLE, int);
HANDLE CreateFileMappingW(HANDLE, void *, DWORD, DWORD, DWORD, const WCHAR *); void *MapViewOfFile(HANDLE, DWORD, DWORD, DWORD, DWORD); BOOL UnmapViewOfFile(const void *);
HWND FindWindowW(const WCHAR *, const WCHAR *); BOOL PostMessageW(HWND, UINT, WPARAM, LPARAM);
MMRESULT waveOutOpen(HWAVEOUT *, UINT, const WAVEFORMATEX *, DWORD, DWORD, DWORD); MMRESULT waveOutClose(HWAVEOUT); MMRESULT waveOutReset(HWAVEOUT); MMRESULT waveOutPrepareHeader(HWAVEOUT, WAVEHDR *, UINT); MMRESULT waveOutUnprepareHeader(HWAVEOUT, WAVEHDR *, UINT); MMRESULT waveOutWrite(HWAVEOUT, WAVEHDR *, UINT);
UINT waveOutGetNumDevs(void);
MMRESULT waveInOpen(HWAVEIN *, UINT, const WAVEFORMATEX *, DWORD, DWORD, DWORD); MMRESULT waveInClose(HWAVEIN); MMRESULT waveInStart(HWAVEIN); MMRESULT waveInStop(HWAVEIN); MMRESULT waveInReset(HWAVEIN); MMRESULT waveInPrepareHeader(HWAVEIN, WAVEHDR *, UINT); MMRESULT waveInUnprepareHeader(HWAVEIN, WAVEHDR *, UINT); MMRESULT waveInAddBuffer(HWAVEIN, WAVEHDR *, UINT);
#define WAIT_TIMEOUT 258
LONG InterlockedCompareExchange(volatile LONG *, LONG, LONG); LONG InterlockedIncrement(volatile LONG *); LONG InterlockedDecrement(volatile LONG *);        /* the driver's */
void SetLastError(DWORD); HMODULE GetModuleHandleW(const WCHAR *); BOOL FreeLibrary(HMODULE); void *LocalAlloc(UINT, DWORD); void *LocalFree(void *); BOOL ReleaseSemaphore(HANDLE, LONG, LONG *);
#define GetCurrentThread() ((HANDLE)0x41)                                    /* the CE pseudo handles */
#define GetCurrentProcess() ((HANDLE)0x42)
void *memcpy(void *, const void *, size_t); void *memmove(void *, const void *, size_t); void *memset(void *, int, size_t);
#endif
