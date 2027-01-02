/*
 * lua_hook.c - inject a Lua chunk into the game's Lua VM
 *
 * Hooks luaL_loadstring / luaL_loadbuffer IAT slots of every game module that
 * imports them. On the first call the wrapper loads our chunk into the same
 * lua_State (on the caller's thread, so the VM is in a safe state).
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
    "local targets = {\n"
    "  \"GameNetManager\",\"CNetwork_Msg\",\"ClientWorldContainer\",\"ActorItemManager\",\n"
    "  \"DropItemComponent\",\"LuaInterfaceProxy\",\"SandboxRuntime\",\"LuaInterface\",\n"
    "  \"CommonUtil\",\"PlatformUtility\",\"SecurityBridge\",\"StatisticsTools\",\n"
    "  \"GetClientGameManager\",\"GetGlobalEventSystem\",\"GetSandboxActorSubsystem\",\n"
    "  \"GetClientApp\",\"GetGameInfo\",\"GetDeviceManager\",\"GetIWorldConfig\"\n"
    "}\n"
    "local out = {}\n"
    "local function w(s) out[#out+1] = tostring(s) end\n"
    "local ok, err = pcall(function()\n"
    "  for _, name in ipairs(targets) do\n"
    "    local v = _G[name]\n"
    "    w(\"=== \" .. name .. \" (\" .. type(v) .. \") ===\")\n"
    "    if type(v) == \"table\" then\n"
    "      local ks = {}\n"
    "      for k in pairs(v) do ks[#ks+1] = k end\n"
    "      table.sort(ks, function(a,b) return tostring(a) < tostring(b) end)\n"
    "      for _, k in ipairs(ks) do\n"
    "        local x = v[k]\n"
    "        local extra = \"\"\n"
    "        if type(x) == \"function\" then\n"
    "          local ok2, info = pcall(debug.getinfo, x)\n"
    "          if ok2 and info then\n"
    "            extra = \" [\" .. tostring(info.what) .. \" \" .. tostring(info.short_src) .. \":\" .. tostring(info.linedefined) .. \"]\"\n"
    "          end\n"
    "        end\n"
    "        w(tostring(k) .. \"\\t\" .. type(x) .. extra)\n"
    "      end\n"
    "      local mt = getmetatable(v)\n"
    "      if mt then\n"
    "        w(\"-- metatable --\")\n"
    "        local ok3 = pcall(function() for k, x in pairs(mt) do w(tostring(k) .. \"\\t\" .. type(x)) end end)\n"
    "        if not ok3 then w(\"(metatable not iterable)\") end\n"
    "      end\n"
    "    elseif type(v) == \"userdata\" then\n"
    "      local mt = getmetatable(v)\n"
    "      if mt then\n"
    "        w(\"-- metatable --\")\n"
    "        local ok3 = pcall(function() for k, x in pairs(mt) do w(tostring(k) .. \"\\t\" .. type(x)) end end)\n"
    "        if not ok3 then w(\"(metatable not iterable)\") end\n"
    "      else\n"
    "        w(\"(no metatable)\")\n"
    "      end\n"
    "    end\n"
    "  end\n"
    "end)\n"
    "if not ok then w(\"ERR \" .. tostring(err)) end\n"
    "local f = io.open(\"lua_api.txt\", \"w\")\n"
    "if f then f:write(table.concat(out, \"\\n\")); f:close() end\n"
    "\n";

typedef struct {
    const char *mod;
    DWORD rva;
    int is_buffer;
    int patched;
} Slot;

static Slot g_slots[] = {
    { "libiworld.dll",            0x013DE4F0, 0, 0 },
    { "libtolua.dll",             0x0000C120, 1, 0 },
    { "libMiniBaseEngine.dll",    0x005E8CD4, 0, 0 },
    { "libMiniBaseEngine.dll",    0x005E8D9C, 1, 0 },
    { "libSandboxEngineDriver.dll", 0x004EE448, 1, 0 },
};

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
    if (!injected) marker("lua_chunk_name.txt", name ? name : "(null)");
    try_inject(L);
    return real_lb(L, buff, sz, name);
}

static void patch_slots(void)
{
    unsigned i;
    for (i = 0; i < sizeof(g_slots) / sizeof(g_slots[0]); i++) {
        Slot *s = &g_slots[i];
        HMODULE h;
        DWORD *slot;
        DWORD old;
        if (s->patched) continue;
        h = GetModuleHandleA(s->mod);
        if (!h) continue;
        slot = (DWORD *)((char *)h + s->rva);
        if (VirtualProtect(slot, 4, PAGE_READWRITE, &old)) {
            *slot = s->is_buffer ? (DWORD)(DWORD_PTR)&hook_lb : (DWORD)(DWORD_PTR)&hook_ls;
            VirtualProtect(slot, 4, old, &old);
            s->patched = 1;
            {
                char buf[96];
                wsprintfA(buf, "patched %s+0x%X\n", s->mod, s->rva);
                marker("luahook3.txt", buf);
            }
        }
    }
}

static DWORD WINAPI hook_thread(LPVOID p)
{
    HMODULE hl;
    int i;

    for (i = 0; i < 600; i++) {
        hl = GetModuleHandleA("lua51.dll");
        if (hl) break;
        Sleep(100);
    }
    if (!hl) { marker("luahook.txt", "lua51 not found\n"); return 0; }

    real_ls = (luaL_loadstring_t)GetProcAddress(hl, "luaL_loadstring");
    real_lb = (luaL_loadbuffer_t)GetProcAddress(hl, "luaL_loadbuffer");
    real_pcall = (lua_pcall_t)GetProcAddress(hl, "lua_pcall");
    if (!real_ls || !real_lb || !real_pcall) { marker("luahook.txt", "proc not found\n"); return 0; }

    for (i = 0; i < 600; i++) {
        patch_slots();
        Sleep(100);
    }
    return 0;
}

void lua_hook_start(void)
{
    CreateThread(NULL, 0, hook_thread, NULL, 0, NULL);
}
