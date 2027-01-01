/*
 * lua_hook.c - inject a Lua chunk into the game's Lua VM
 *
 * Two IAT slots are hooked:
 *   libiworld.dll + 0x13DE4F0  -> luaL_loadstring (imported from lua51.dll)
 *   libtolua.dll  + 0x0000C120 -> luaL_loadbuffer (imported from lua51.dll)
 *
 * A thread waits for the modules, replaces the slots with our wrappers, and on
 * the first call loads our chunk into that lua_State (caller's thread, so the
 * VM is in a safe state).
 */
#include <windows.h>

typedef int (__cdecl *luaL_loadstring_t)(void *L, const char *s);
typedef int (__cdecl *luaL_loadbuffer_t)(void *L, const char *buff, size_t sz, const char *name);
typedef int (__cdecl *lua_pcall_t)(void *L, int nargs, int nresults, int errfunc);

static luaL_loadstring_t real_ls;
static luaL_loadbuffer_t real_lb;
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

static void try_inject(void *L)
{
    if (injected) return;
    injected = 1;
    marker("luahook.txt", "hook fired\n");
    if (real_ls && real_pcall) {
        int r = real_ls(L, PAYLOAD);
        if (r == 0)
            real_pcall(L, 0, 0, 0);
        marker("luahook2.txt", r == 0 ? "payload loaded\n" : "payload load failed\n");
    }
}

static int __cdecl hook_ls(void *L, const char *s)
{
    try_inject(L);
    return real_ls(L, s);
}

static int __cdecl hook_lb(void *L, const char *buff, size_t sz, const char *name)
{
    try_inject(L);
    return real_lb(L, buff, sz, name);
}

static DWORD WINAPI hook_thread(LPVOID p)
{
    HMODULE hw = NULL, ht = NULL, hl = NULL;
    int i;

    for (i = 0; i < 1200; i++) {
        hw = GetModuleHandleA("libiworld.dll");
        ht = GetModuleHandleA("libtolua.dll");
        if (hw && ht) break;
        Sleep(100);
    }
    if (!hw) { marker("luahook.txt", "libiworld not found\n"); return 0; }

    hl = GetModuleHandleA("lua51.dll");
    if (!hl) { marker("luahook.txt", "lua51 not found\n"); return 0; }

    real_ls = (luaL_loadstring_t)GetProcAddress(hl, "luaL_loadstring");
    real_lb = (luaL_loadbuffer_t)GetProcAddress(hl, "luaL_loadbuffer");
    real_pcall = (lua_pcall_t)GetProcAddress(hl, "lua_pcall");
    if (!real_ls || !real_lb || !real_pcall) { marker("luahook.txt", "proc not found\n"); return 0; }

    {
        DWORD *slot = (DWORD *)((char *)hw + 0x13DE4F0);
        DWORD old;
        if (VirtualProtect(slot, 4, PAGE_READWRITE, &old)) {
            *slot = (DWORD)(DWORD_PTR)&hook_ls;
            VirtualProtect(slot, 4, old, &old);
            marker("luahook.txt", "iworld loadstring patched\n");
        }
    }
    if (ht) {
        DWORD *slot = (DWORD *)((char *)ht + 0x0000C120);
        DWORD old;
        if (VirtualProtect(slot, 4, PAGE_READWRITE, &old)) {
            *slot = (DWORD)(DWORD_PTR)&hook_lb;
            VirtualProtect(slot, 4, old, &old);
            marker("luahook3.txt", "tolua loadbuffer patched\n");
        }
    } else {
        marker("luahook3.txt", "libtolua not loaded\n");
    }
    return 0;
}

void lua_hook_start(void)
{
    CreateThread(NULL, 0, hook_thread, NULL, 0, NULL);
}
