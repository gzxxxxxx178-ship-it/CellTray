#include "Startup.h"
#include <shlobj.h>

namespace {
constexpr wchar_t description[]=L"外设电量 · 登录后在托盘运行";
constexpr wchar_t args[]=L"--background";

// Only load the Shell link implementation when the menu needs it.
struct ShortcutSession {
    HRESULT init=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    IShellLinkW *link=nullptr;
    IPersistFile *file=nullptr;
    ShortcutSession() {
        if (SUCCEEDED(init) && SUCCEEDED(CoCreateInstance(CLSID_ShellLink,nullptr,
            CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&link)))) {
            link->QueryInterface(IID_PPV_ARGS(&file));
        }
    }
    ~ShortcutSession() {
        if (file) file->Release();
        if (link) link->Release();
        if (SUCCEEDED(init)) CoUninitialize();
    }
};
}

bool StartupLink::locate() {
    DWORD n=GetModuleFileNameW(nullptr,target,ARRAYSIZE(target));
    if (!n || n>=ARRAYSIZE(target)) return false;
    wchar_t folder[MAX_PATH]{};
    return SHGetFolderPathW(nullptr,CSIDL_STARTUP,nullptr,SHGFP_TYPE_CURRENT,folder)==S_OK &&
        SUCCEEDED(StringCchPrintfW(path,ARRAYSIZE(path),L"%ls\\CellTray.lnk",folder));
}

StartupState StartupLink::state() const {
    if (!path[0] || !target[0]) return StartupState::Error;
    DWORD attr=GetFileAttributesW(path);
    if (attr==INVALID_FILE_ATTRIBUTES)
        return GetLastError()==ERROR_FILE_NOT_FOUND ? StartupState::Off : StartupState::Error;
    if (attr & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) return StartupState::Conflict;
    ShortcutSession shell;
    if (!shell.file || FAILED(shell.file->Load(path,STGM_READ))) return StartupState::Error;
    wchar_t exe[MAX_PATH]{}, command[128]{}, label[128]{};
    if (shell.link->GetPath(exe,ARRAYSIZE(exe),nullptr,SLGP_RAWPATH)!=S_OK ||
        FAILED(shell.link->GetArguments(command,ARRAYSIZE(command)))) return StartupState::Error;
    if (!_wcsicmp(exe,target)) return StartupState::On;
    // Recognize links from the original portable version after moving the EXE.
    if (!wcscmp(command,args) && SUCCEEDED(shell.link->GetDescription(label,ARRAYSIZE(label))) &&
        !wcscmp(label,description)) return StartupState::Moved;
    return StartupState::Conflict;
}

bool StartupLink::set(bool enabled) const {
    const auto before=state();
    if (before==StartupState::Error || before==StartupState::Conflict) return false;
    if (!enabled) {
        if (before==StartupState::Off) return true;
        return before==StartupState::On && DeleteFileW(path)!=FALSE;
    }
    if (before==StartupState::On) return true;
    wchar_t folder[MAX_PATH]{};
    if (FAILED(StringCchCopyW(folder,ARRAYSIZE(folder),target))) return false;
    auto slash=wcsrchr(folder,L'\\');
    if (!slash) return false;
    slash[1]=0;
    ShortcutSession shell;
    return shell.file && SUCCEEDED(shell.link->SetPath(target)) &&
        SUCCEEDED(shell.link->SetWorkingDirectory(folder)) &&
        SUCCEEDED(shell.link->SetArguments(args)) &&
        SUCCEEDED(shell.link->SetDescription(description)) &&
        SUCCEEDED(shell.file->Save(path,TRUE));
}
