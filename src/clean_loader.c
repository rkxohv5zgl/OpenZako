#include <windows.h>

typedef int (__stdcall *LibWorldEntry)(HINSTANCE, HINSTANCE, LPSTR, int);

static void fail(const char *msg)
{
    MessageBoxA(NULL, msg, "MiniGameAppBase", MB_ICONERROR | MB_OK);
    ExitProcess(1);
}

static void get_libiworld_path(wchar_t *out, DWORD out_chars)
{
    wchar_t path[MAX_PATH];
    DWORD n = GetModuleFileNameW(NULL, path, MAX_PATH);
    if (n == 0 || n >= MAX_PATH)
        fail("GetModuleFileNameW failed");
    while (n > 0 && path[n - 1] != L'\\' && path[n - 1] != L'/')
        n--;
    if (n == 0)
        fail("cannot find host directory");
    if (n + 14 >= out_chars)
        fail("host path too long");
    CopyMemory(out, path, n * sizeof(wchar_t));
    out[n] = 0;
    lstrcatW(out, L"libiworld.dll");
}

static LPSTR get_cmdline(void)
{
    LPSTR p = GetCommandLineA();
    if (p == NULL)
        return NULL;
    if (*p == '"') {
        p++;
        while (*p && *p != '"')
            p++;
        if (*p == '"')
            p++;
    } else {
        while (*p && *p != ' ' && *p != '\t')
            p++;
    }
    while (*p == ' ' || *p == '\t')
        p++;
    return p;
}

void __stdcall Entry(void)
{
    wchar_t dll_path[MAX_PATH];
    get_libiworld_path(dll_path, MAX_PATH);

    HMODULE h = LoadLibraryW(dll_path);
    if (h == NULL)
        fail("LoadLibraryW(libiworld.dll) failed");

    /* libiworld.dll 的导出名表没有排序，GetProcAddress 按名字做二分查找会失败；
       真实宿主是按哈希查导出的。这里直接按序号取：ordinal 4173，RVA 0x759420。 */
    LibWorldEntry entry = (LibWorldEntry)GetProcAddress(h, (LPCSTR)4173);
    if (entry == NULL)
        entry = (LibWorldEntry)GetProcAddress(h, "ttHRnhbN71NODmuH");
    if (entry == NULL)
        fail("GetProcAddress(libiworld entry) failed");

    HINSTANCE host = GetModuleHandleW(NULL);
    LPSTR cmdline = get_cmdline();
    STARTUPINFOW si;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    GetStartupInfoW(&si);
    int show = (si.dwFlags & STARTF_USESHOWWINDOW) ? si.wShowWindow : SW_SHOWDEFAULT;

    entry(host, NULL, cmdline, show);

    ExitProcess(0);
}

BOOL WINAPI DllMain(HINSTANCE hinst, DWORD reason, LPVOID reserved)
{
    (void)hinst; (void)reason; (void)reserved;
    return TRUE;
}
