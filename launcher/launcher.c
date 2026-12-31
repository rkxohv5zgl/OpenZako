/*
 * launcher.c - 32-bit Windows launcher for MiniGameApp.exe
 *
 * usage: launcher.exe [args...]
 *   no args: use the default no-account params
 *   args:    passed through to MiniGameApp.exe
 *
 * build (mingw):
 *   i686-w64-mingw32-gcc -O2 -o launcher.exe launcher.c
 */

#include <windows.h>
#include <stdio.h>
#include <string.h>

static const char *DEFAULT_ARGS =
    "parenthwnd=0&baseinfo=YWNjb3VudD1NTldQQyZvcGVuc3RyaW5nPSZhcGlpZD0xMTA*";

int main(int argc, char **argv)
{
    char dir[MAX_PATH];
    DWORD n = GetModuleFileNameA(NULL, dir, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) {
        fputs("GetModuleFileNameA failed\n", stderr);
        return 1;
    }
    char *slash = strrchr(dir, '\\');
    if (slash == NULL) {
        fputs("no directory in own path\n", stderr);
        return 1;
    }
    slash[1] = '\0';

    char game[MAX_PATH];
    if (strlen(dir) + strlen("MiniGameApp.exe") + 1 > MAX_PATH) {
        fputs("path too long\n", stderr);
        return 1;
    }
    strcpy(game, dir);
    strcat(game, "MiniGameApp.exe");
    if (GetFileAttributesA(game) == INVALID_FILE_ATTRIBUTES) {
        fprintf(stderr, "missing %s\n", game);
        return 1;
    }

    char args[2048];
    args[0] = '\0';
    if (argc > 1) {
        for (int i = 1; i < argc; i++) {
            if (i > 1)
                strcat(args, " ");
            strcat(args, argv[i]);
        }
    } else {
        strcpy(args, DEFAULT_ARGS);
    }

    char cmd[3072];
    _snprintf(cmd, sizeof(cmd), "\"%s\" %s", game, args);
    cmd[sizeof(cmd) - 1] = '\0';

    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    if (!CreateProcessA(game, cmd, NULL, NULL, FALSE, 0, NULL, dir, &si, &pi)) {
        fprintf(stderr, "CreateProcessA failed: %lu\n", GetLastError());
        return 1;
    }

    printf("started MiniGameApp.exe pid=%lu\n", pi.dwProcessId);
    fflush(stdout);
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 0;
    GetExitCodeProcess(pi.hProcess, &code);
    printf("MiniGameApp.exe exited with %lu\n", code);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    return (int)code;
}
