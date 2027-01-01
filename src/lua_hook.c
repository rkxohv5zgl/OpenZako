/*
 * lua_hook.c - inject a Lua chunk into the game's Lua VM
 *
 * libiworld.dll imports luaL_loadstring through its IAT at RVA 0x13DE4F0.
 * A thread waits for libiworld.dll, replaces that slot with hook_ls, and on
 * the first call loads our chunk into the same lua_State (on the caller's
 * thread, so the VM is in a safe state).
 */
#include <windows.h>

typedef int (__cdecl *luaL_loadstring_t)(void *L, const char *s);
typedef int (__cdecl *lua_pcall_t)(void *L, int nargs, int nresults, int errfunc);

static luaL_loadstring_t real_ls;
static lua_pcall_t real_pcall;
static int injected = 0;

static const char *PAYLOAD =
    "local ok = pcall(function()\n"
    "  local f = io and io.open\n"
    "  if f then\n"
    "    local h = f('lua_inject.txt', 'w')\n"
    "    if h then h:write('injected\\n'); h:close() end\n"
    "  end\n"
    "end)\n";

static void marker(const char *name, const char *text)
{
    HANDLE h = CreateFileA(name, GENERIC_WRITE, FILE_SHARE_READ, NULL,
                           CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    DWORD w;
    if (h != INVALID_HANDLE_VALUE) {
        WriteFile(h, text, (DWORD)strlen(text), &w, NULL);
        CloseHandle(h);
    }
}

static int __cdecl hook_ls(void *L, const char *s)
{
    if (!injected) {
        injected = 1;
        marker("luahook.txt", "hook fired\n");
        if (real_ls && real_pcall) {
            int r = real_ls(L, PAYLOAD);
            if (r == 0)
                real_pcall(L, 0, 0, 0);
            marker("luahook2.txt", r == 0 ? "payload loaded\n" : "payload load failed\n");
        }
    }
    return real_ls(L, s);
}

static DWORD WINAPI hook_thread(LPVOID p)
{
    HMODULE hw = NULL, hl = NULL;
    int i;
    DWORD *slot;
    DWORD old;

    for (i = 0; i < 1200; i++) {
        hw = GetModuleHandleA("libiworld.dll");
        if (hw) break;
        Sleep(100);
    }
    if (!hw) { marker("luahook.txt", "libiworld not found\n"); return 0; }

    hl = GetModuleHandleA("lua51.dll");
    if (!hl) { marker("luahook.txt", "lua51 not found\n"); return 0; }

    real_ls = (luaL_loadstring_t)GetProcAddress(hl, "luaL_loadstring");
    real_pcall = (lua_pcall_t)GetProcAddress(hl, "lua_pcall");
    if (!real_ls || !real_pcall) { marker("luahook.txt", "proc not found\n"); return 0; }

    slot = (DWORD *)((char *)hw + 0x13DE4F0);
    if (VirtualProtect(slot, 4, PAGE_READWRITE, &old)) {
        *slot = (DWORD)(DWORD_PTR)&hook_ls;
        VirtualProtect(slot, 4, old, &old);
        marker("luahook.txt", "iat patched\n");
    } else {
        marker("luahook.txt", "virtualprotect failed\n");
    }
    return 0;
}

void lua_hook_start(void)
{
    CreateThread(NULL, 0, hook_thread, NULL, 0, NULL);
}
