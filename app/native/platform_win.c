/* Windows: the few things Blood's standard library has no call for. See platform.m for macOS. */
#include <windows.h>
#include <ole2.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <stdint.h>
#include <stdio.h>
#include <wchar.h>

static BOOL widen(const uint8_t *s, size_t n, WCHAR *out, int cap)
{
    int len = n == 0 ? 0 : MultiByteToWideChar(CP_UTF8, 0, (const char *)s, (int)n, out, cap - 1);
    out[len] = 0;
    return len > 0;
}

/* Writes the full path of this executable as UTF-8 and returns its length, or 0. */
uint64_t scanapp_exe_path(uint8_t *out, size_t cap)
{
    static WCHAR wide[32768];
    DWORD n = GetModuleFileNameW(NULL, wide, 32768);
    if (n == 0 || n >= 32768) return 0;
    int len = WideCharToMultiByte(CP_UTF8, 0, wide, (int)n, (char *)out, (int)cap, NULL, NULL);
    return len > 0 ? (uint64_t)len : 0;
}

/* 1 if reading standard input would not wait: there is data, or the other side hung up. */
int64_t scanapp_stdin_waiting(void)
{
    HANDLE in = GetStdHandle(STD_INPUT_HANDLE);
    DWORD ready = 0;
    if (GetFileType(in) != FILE_TYPE_PIPE) return 1;
    return !PeekNamedPipe(in, NULL, 0, NULL, &ready, NULL) || ready > 0;
}

static BOOL CALLBACK icon_one(HWND w, LPARAM path)
{
    for (int big = 0; big <= 1; big++) {
        int px = GetSystemMetrics(big ? SM_CXICON : SM_CXSMICON);
        HANDLE icon = LoadImageW(NULL, (const WCHAR *)path, IMAGE_ICON, px, px, LR_LOADFROMFILE);
        if (icon) SendMessageW(w, WM_SETICON, big ? ICON_BIG : ICON_SMALL, (LPARAM)icon);
    }
    return TRUE;
}

/* Gives the window the icon installed next to the program; Blood's window class has none. */
void scanapp_set_icon(void)
{
    static WCHAR path[32768];
    DWORD n = GetModuleFileNameW(NULL, path, 32768);
    if (n == 0 || n >= 32700) return;
    while (n > 0 && path[n - 1] != L'\\') n--;
    wcscpy(path + n, L"printerrevived.ico");
    EnumThreadWindows(GetCurrentThreadId(), icon_one, (LPARAM)path);
}

/* Asks where to save. Returns the length of the UTF-8 path, 0 if cancelled, -1 if it failed. */
int64_t scanapp_save_dialog(const uint8_t *name, size_t name_len, const uint8_t *ext, size_t ext_len,
                            uint8_t *out, size_t cap)
{
    WCHAR wname[512], wext[16], pattern[32];
    int64_t result = -1;
    IFileSaveDialog *dlg = NULL;
    IShellItem *item = NULL;
    PWSTR path = NULL;
    widen(name, name_len, wname, 512);
    if (!widen(ext, ext_len, wext, 16)) return -1;
    swprintf(pattern, 32, L"*.%ls", wext);
    COMDLG_FILTERSPEC type = { wext, pattern };

    HRESULT com = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    if (FAILED(CoCreateInstance(&CLSID_FileSaveDialog, NULL, CLSCTX_INPROC_SERVER, &IID_IFileSaveDialog, (void **)&dlg)))
        goto done;
    IFileSaveDialog_SetFileTypes(dlg, 1, &type);
    IFileSaveDialog_SetDefaultExtension(dlg, wext);
    IFileSaveDialog_SetFileName(dlg, wname);
    HRESULT hr = IFileSaveDialog_Show(dlg, GetActiveWindow());
    if (hr == HRESULT_FROM_WIN32(ERROR_CANCELLED)) { result = 0; goto done; }
    if (FAILED(hr) || FAILED(IFileSaveDialog_GetResult(dlg, &item))) goto done;
    if (FAILED(IShellItem_GetDisplayName(item, SIGDN_FILESYSPATH, &path))) goto done;
    int len = WideCharToMultiByte(CP_UTF8, 0, path, (int)wcslen(path), (char *)out, (int)cap, NULL, NULL);
    if (len > 0) result = len;
done:
    if (path) CoTaskMemFree(path);
    if (item) IShellItem_Release(item);
    if (dlg) IFileSaveDialog_Release(dlg);
    if (SUCCEEDED(com)) CoUninitialize();
    return result;
}

void scanapp_reveal(const uint8_t *path, size_t len)
{
    static WCHAR wide[32768];
    if (!widen(path, len, wide, 32768)) return;
    HRESULT com = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    PIDLIST_ABSOLUTE item = ILCreateFromPathW(wide);
    if (item) {
        SHOpenFolderAndSelectItems(item, 0, NULL, 0);
        ILFree(item);
    }
    if (SUCCEEDED(com)) CoUninitialize();
}
