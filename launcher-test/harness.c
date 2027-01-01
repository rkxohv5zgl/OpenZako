/*
 * harness.c - drive start.mnw (the game launcher DLL) like MicroMiniNew does
 *
 * 1. LoadLibrary("start.mnw")
 * 2. GameStart(hwnd, "")        -> init
 * 3. ReGameStart("baseinfo=...") -> submit no-account default params
 * 4. pump messages + MsgHandle(hwnd) for a while
 * 5. GameStop()
 *
 * build: i686-w64-mingw32-gcc -O2 -o harness.exe harness.c -municode
 */

#include <windows.h>
#include <tlhelp32.h>
#include <stdio.h>

typedef int  (__cdecl *GameStart_t)(HWND, const char *);
typedef void (__cdecl *GameStop_t)(void);
typedef void (__cdecl *MsgHandle_t)(HWND);
typedef void (__cdecl *GetDescAndLoadstep_t)(char *, float *);
typedef void (__cdecl *ReGameStart_t)(const char *);
typedef void (__cdecl *CancelDownload_t)(void);

static const char *DEFAULT_BASEINFO =
    "baseinfo=YWNjb3VudD1NTldQQyZvcGVuc3RyaW5nPSZhcGlpZD0xMTA*";

static LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    return DefWindowProcA(h, m, w, l);
}

static int count_proc(const char *name)
{
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32 pe;
    int n = 0;
    if (snap == INVALID_HANDLE_VALUE) return -1;
    pe.dwSize = sizeof(pe);
    if (Process32First(snap, &pe)) {
        do {
            if (_stricmp(pe.szExeFile, name) == 0) n++;
        } while (Process32Next(snap, &pe));
    }
    CloseHandle(snap);
    return n;
}

int main(int argc, char **argv)
{
    WNDCLASSA wc;
    HWND hwnd;
    HMODULE h;
    GameStart_t GameStart;
    GameStop_t GameStop;
    MsgHandle_t MsgHandle;
    ReGameStart_t ReGameStart;
    DWORD t0;
    int wait_s = 90;
    int r;

    if (argc > 1) wait_s = atoi(argv[1]);

    ZeroMemory(&wc, sizeof(wc));
    wc.lpfnWndProc = WndProc;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.lpszClassName = "SmnwHost";
    RegisterClassA(&wc);
    hwnd = CreateWindowExA(0, "SmnwHost", "host", WS_OVERLAPPEDWINDOW,
                           0, 0, 320, 240, NULL, NULL, wc.hInstance, NULL);
    if (hwnd == NULL) { printf("CreateWindow failed %lu\n", GetLastError()); return 1; }

    h = LoadLibraryA("start.mnw");
    if (h == NULL) { printf("LoadLibrary(start.mnw) failed %lu\n", GetLastError()); return 1; }

    GameStart = (GameStart_t)GetProcAddress(h, "GameStart");
    GameStop = (GameStop_t)GetProcAddress(h, "GameStop");
    MsgHandle = (MsgHandle_t)GetProcAddress(h, "MsgHandle");
    ReGameStart = (ReGameStart_t)GetProcAddress(h, "ReGameStart");
    if (!GameStart || !GameStop || !MsgHandle || !ReGameStart) {
        printf("GetProcAddress failed\n"); return 1;
    }

    r = GameStart(hwnd, "");
    printf("GameStart -> %d\n", r);
    fflush(stdout);

    ReGameStart(DEFAULT_BASEINFO);
    printf("ReGameStart sent\n");
    fflush(stdout);

    t0 = GetTickCount();
    while (GetTickCount() - t0 < (DWORD)wait_s * 1000) {
        MSG msg;
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }
        MsgHandle(hwnd);
        if (count_proc("MiniGameApp.exe") > 0) {
            printf("MiniGameApp appeared after %lu ms (iworldpc=%d)\n", GetTickCount() - t0, count_proc("iworldpc.exe"));
            fflush(stdout);
            break;
        }
        Sleep(50);
    }

    printf("iworldpc=%d MiniGameApp=%d\n", count_proc("iworldpc.exe"), count_proc("MiniGameApp.exe"));
    fflush(stdout);

    GameStop();
    FreeLibrary(h);
    return 0;
}
