#include "Panel.h"
#include "Startup.h"
#include "Reminder.h"
#include "Version.h"
#include <windowsx.h>
#include <shellapi.h>
#include <dwmapi.h>
#include <imm.h>

static int min(int a,int b) { return a<b?a:b; }
static int max(int a,int b) { return a>b?a:b; }

static const UINT TrayEvent = WM_APP+1, ScanDone = WM_APP+2, ShowPanel = WM_APP+3;
static const wchar_t ClassName[] = L"CellTray.Native.06F1A98F";
static HWND window;
static Panel panel;
static Snapshot current, pending;
static HANDLE worker;
static bool canRetry;
static UINT taskbarCreated;
static ULONGLONG dismissed;
static NOTIFYICONDATAW tray{};
static LowBattery alerts;
static bool added;
static int iconKey = -9999;
static RECT area;
static const wchar_t project[]=L"https://github.com/gzxxxxxx178-ship-it/CellTray";

static bool dark(const wchar_t *key) {
    DWORD value = 1, len = sizeof value;
    RegGetValueW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                 key,RRF_RT_REG_DWORD,nullptr,&value,&len);
    return !value;
}

// Rasterize directly into the shell icon. No graphics runtime needed in the tray.
static HICON makeIcon(int level, bool night) {
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth=32; info.bmiHeader.biHeight=-32;
    info.bmiHeader.biPlanes=1; info.bmiHeader.biBitCount=32;
    DWORD *pixels = nullptr;
    auto image=CreateDIBSection(nullptr,&info,DIB_RGB_COLORS,(void**)&pixels,nullptr,0);
    if (!image) return nullptr;
    DWORD ink=night ? 0xffffffff : 0xff172938;
    DWORD fill=level <= 10 ? 0xffff6347 : level <= 25 ? 0xffffa500 : 0xff00b88d;
    for (int y=0;y<32;++y) for (int x=0;x<32;++x) {
        DWORD c=0;
        if (x>=1 && x<28 && y>=6 && y<26 &&
            (x>=3 || (y>=8 && y<24)) && (x<26 || (y>=8 && y<24))) c=ink;
        if (x>=4 && x<25 && y>=9 && y<23) c=0;
        if (x>=29 && y>=12 && y<20) c=ink;
        if (level>=0 && x>=6 && x<6+max(2,17*level/100) && y>=11 && y<21) c=fill;
        if (level<0 && x>=11 && x<18 && y>=15 && y<18) c=ink;
        pixels[y*32+x]=c;
    }
    BYTE mask[128]{};
    ICONINFO ii{TRUE,0,0,CreateBitmap(32,32,1,1,mask),image};
    auto result=CreateIconIndirect(&ii);
    DeleteObject(ii.hbmMask);
    DeleteObject(image);
    return result;
}

static void updateTray() {
    int level = -1;
    wchar_t tip[128] = L"外设电量";
    for (int i=0; i<current.count; ++i) {
        auto &d=current.items[i];
        if (d.level>=0 && (level<0 || d.level<level)) level=d.level;
        wchar_t value[12],row[160];
        if (d.level>=0) StringCchPrintfW(value,12,L"%ls%d%%",d.estimated?L"约":L"",d.level);
        StringCchPrintfW(row,160,L"\n%ls  %ls",d.name,d.level>=0 ? value : d.unsupported ? L"未适配" : d.receiver ? L"未响应" : d.note ? d.note : L"未知");
        if (wcslen(tip)+wcslen(row)<ARRAYSIZE(tip)) StringCchCatW(tip,128,row);
    }
    bool night=dark(L"SystemUsesLightTheme");
    int key=level+(night?200:0);
    if (key==iconKey && added && !wcscmp(tip,tray.szTip)) return;
    if (key!=iconKey) {
        HICON fresh=makeIcon(level,night);
        if (fresh) {
            if (tray.hIcon) DestroyIcon(tray.hIcon);
            tray.hIcon=fresh;
            iconKey=key;
        }
    }
    StringCchCopyW(tray.szTip,ARRAYSIZE(tray.szTip),tip);
    if (added && Shell_NotifyIconW(NIM_MODIFY,&tray)) return;
    added=Shell_NotifyIconW(NIM_ADD,&tray);
    if (!added) SetTimer(window,2,2000,nullptr);
    else KillTimer(window,2);
}

static bool notify(const wchar_t *body,bool test) {
    if (!added) return false;
    NOTIFYICONDATAW info{};
    info.cbSize=sizeof info;
    info.hWnd=tray.hWnd;
    info.uID=tray.uID;
    info.uFlags=NIF_INFO;
    info.dwInfoFlags=(test?NIIF_INFO:NIIF_WARNING)|NIIF_RESPECT_QUIET_TIME;
    StringCchCopyW(info.szInfoTitle,ARRAYSIZE(info.szInfoTitle),
                   test?L"CellTray · 通知测试":L"外设电量低");
    StringCchCopyW(info.szInfo,ARRAYSIZE(info.szInfo),body);
    return Shell_NotifyIconW(NIM_MODIFY,&info)!=FALSE;
}

static bool notifyLow(const wchar_t *body) { return notify(body,false); }

static bool testNotification() {
    return notify(L"这是一条测试通知，设备实际电量和提醒设置未变。",true);
}

static DWORD WINAPI poll(void*) {
    pending = Snapshot{};
    readHid(pending);
    readBluetooth(pending);
    PostMessageW(window,ScanDone,0,0);
    return 0;
}

static void refresh(bool allowRetry=true) {
    if (worker) return;
    KillTimer(window,3);
    canRetry=allowRetry;
    worker=CreateThread(nullptr,0,poll,nullptr,0,nullptr);
    panel.busy=worker!=nullptr;
    if (IsWindowVisible(window)) InvalidateRect(window,nullptr,FALSE);
}

static void layout() {
    panel.rows=min(current.count,min(5,max(1,(MulDiv(area.bottom-area.top,96,panel.dpi)-130)/79)));
    panel.first=min(panel.first,current.count-panel.rows);
    int w=panel.px(panel.width), h=panel.px(panel.height());
    SetWindowPos(window,HWND_TOPMOST,area.right-w-panel.px(10),area.bottom-h-panel.px(10),w,h,
                 SWP_SHOWWINDOW|SWP_NOACTIVATE);
    InvalidateRect(window,nullptr,FALSE);
}

static void positionPanel(HMONITOR target) {
    MONITORINFO monitor{};
    monitor.cbSize=sizeof monitor;
    if (!GetMonitorInfoW(target,&monitor)) return;
    area=monitor.rcWork;
    panel.dpi=GetDpiForWindow(window);
    panel.dark=dark(L"AppsUseLightTheme");
    DWORD corner=2, night=panel.dark;
    DwmSetWindowAttribute(window,33,&corner,sizeof corner);
    DwmSetWindowAttribute(window,20,&night,sizeof night);
    layout();
}

static void openPanel() {
    if (!IsWindowEnabled(window)) {
        SetForegroundWindow(GetLastActivePopup(window));
        return;
    }
    POINT cursor;
    GetCursorPos(&cursor);
    positionPanel(MonitorFromPoint(cursor,MONITOR_DEFAULTTONEAREST));
    SetForegroundWindow(window);
    SetFocus(window);
    refresh();
}

static void hidePanel() {
    panel.pinned=false;
    panel.hover=panel.first=0;
    ShowWindow(window,SW_HIDE);
    releaseDrawing();
}

static void settings() {
    ShellExecuteW(nullptr,L"open",L"ms-settings:bluetooth",nullptr,nullptr,SW_SHOWNORMAL);
}

static void onAlertChange(bool saved) {
    if (!saved)
        MessageBoxW(window,L"无法保存提醒设置，请检查当前用户的注册表写入权限。",L"低电量提醒",MB_ICONWARNING);
    else if (alerts.enabled) refresh();
}

static void editAlerts() {
    ReminderEditor editor{alerts.thresholds,alerts.enabled,dark(L"AppsUseLightTheme")};
    auto value=DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(102),window,
                               thresholdDialog,reinterpret_cast<LPARAM>(&editor));
    if (!IsWindowVisible(window)) releaseDrawing();
    if (value==IDOK) onAlertChange(alerts.setThresholds(editor.draft));
    if (value==-1) MessageBoxW(window,L"无法打开设置窗口。",L"低电量提醒",MB_ICONWARNING);
}

// Keep the support report to a small allowlist. Never include names, addresses or serial numbers.
static void formatReport(const Snapshot &scan,wchar_t (&report)[4096]) {
    StringCchCopyW(report,ARRAYSIZE(report),L"CellTray v" CELLTRAY_VERSION L" · Windows x64\r\n");
    if (!scan.count) StringCchCatW(report,ARRAYSIZE(report),L"未发现设备\r\n");
    for (int i=0;i<scan.count;++i) {
        const auto &d=scan.items[i];
        const wchar_t *kind=d.kind==Mouse?L"鼠标":d.kind==Keyboard?L"键盘":d.kind==Audio?L"音频":L"其他";
        const wchar_t *state=d.unsupported?L"未适配":d.receiver?L"未响应":d.level<0?L"无百分比":
                             d.estimated?L"估算":L"已读取";
        wchar_t id[20]{},row[96];
        if (!d.bluetooth && d.vid) StringCchPrintfW(id,20,L" %04X:%04X",d.vid,d.pid);
        StringCchPrintfW(row,96,L"%ls · %ls%ls · %ls\r\n",kind,
                         d.bluetooth?L"蓝牙":d.standard?L"HID":d.cable?L"USB":L"无线接收器",id,state);
        StringCchCatW(report,ARRAYSIZE(report),row);
    }
    if (scan.error) StringCchCatW(report,ARRAYSIZE(report),L"部分设备读取失败\r\n");
}

static bool copyReport() {
    wchar_t report[4096];
    formatReport(current,report);
    SIZE_T bytes=(wcslen(report)+1)*sizeof(wchar_t);
    HGLOBAL block=GlobalAlloc(GMEM_MOVEABLE,bytes);
    if (!block) return false;
    void *data=GlobalLock(block);
    if (!data) { GlobalFree(block); return false; }
    memcpy(data,report,bytes);
    GlobalUnlock(block);
    bool copied=false;
    if (OpenClipboard(window)) {
        copied=EmptyClipboard() && SetClipboardData(CF_UNICODETEXT,block)!=nullptr;
        CloseClipboard();
    }
    if (!copied) GlobalFree(block);
    return copied;
}

static void openProject(const wchar_t *suffix) {
    wchar_t url[160];
    StringCchPrintfW(url,ARRAYSIZE(url),L"%ls%ls",project,suffix);
    if ((INT_PTR)ShellExecuteW(nullptr,L"open",url,nullptr,nullptr,SW_SHOWNORMAL)<=32)
        MessageBoxW(window,url,L"请用浏览器打开",MB_ICONINFORMATION);
}

static HMENU makeMenu(StartupState startup) {
    HMENU m=CreatePopupMenu();
    AppendMenuW(m,MF_STRING,1,L"查看外设电量");
    AppendMenuW(m,MF_STRING,2,L"立即刷新");
    AppendMenuW(m,MF_STRING,3,L"蓝牙和设备");
    AppendMenuW(m,MF_SEPARATOR,0,nullptr);
    AppendMenuW(m,MF_STRING | (startup==StartupState::On ? MF_CHECKED : MF_UNCHECKED),5,L"开机自启");
    AppendMenuW(m,MF_STRING | (alerts.enabled ? MF_CHECKED : MF_UNCHECKED),6,L"低电量提醒");
    wchar_t label[64];
    auto &p=alerts.thresholds.percent;
    auto &on=alerts.thresholds.notify;
    if (on[Mouse] && on[Keyboard] && on[Audio] && p[Mouse]==p[Keyboard] && p[Mouse]==p[Audio])
        StringCchPrintfW(label,ARRAYSIZE(label),L"提醒设置（%d%%）…",p[Mouse]);
    else {
        wchar_t values[Other][8];
        for (int i=0;i<Other;++i)
            StringCchPrintfW(values[i],8,on[i]?L"%d%%":L"关",p[i]);
        StringCchPrintfW(label,ARRAYSIZE(label),L"提醒设置…\t鼠标 %ls · 键盘 %ls · 耳机 %ls",
                         values[Mouse],values[Keyboard],values[Audio]);
    }
    AppendMenuW(m,MF_STRING,7,label);
    AppendMenuW(m,MF_STRING,8,L"发送测试通知");
    AppendMenuW(m,MF_SEPARATOR,0,nullptr);
    HMENU help=CreatePopupMenu();
    AppendMenuW(help,MF_STRING|MF_GRAYED,0,L"CellTray v" CELLTRAY_VERSION);
    AppendMenuW(help,MF_SEPARATOR,0,nullptr);
    AppendMenuW(help,MF_STRING,9,L"复制设备诊断信息");
    AppendMenuW(help,MF_STRING,10,L"查看兼容表");
    AppendMenuW(help,MF_STRING,11,L"反馈问题");
    AppendMenuW(help,MF_STRING,12,L"GitHub 项目主页");
    AppendMenuW(m,MF_POPUP,(UINT_PTR)help,L"帮助与反馈");
    AppendMenuW(m,MF_STRING,4,L"退出");
    return m;
}

static void menu() {
    POINT pt;
    GetCursorPos(&pt);
    StartupLink link;
    auto state=link.locate() ? link.state() : StartupState::Error;
    HMENU m=makeMenu(state);
    SetForegroundWindow(window);
    int choice=TrackPopupMenu(m,TPM_RETURNCMD|TPM_RIGHTBUTTON|TPM_BOTTOMALIGN|TPM_RIGHTALIGN,pt.x,pt.y,0,window,nullptr);
    DestroyMenu(m);
    PostMessageW(window,WM_NULL,0,0);
    switch (choice) {
        case 1: openPanel(); break;
        case 2: refresh(); break;
        case 3: settings(); break;
        case 4: DestroyWindow(window); break;
        case 6: onAlertChange(alerts.setEnabled(!alerts.enabled)); break;
        case 7: editAlerts(); break;
        case 8:
            if (!testNotification())
                MessageBoxW(window,L"Windows 未接收测试通知，请稍后重试。",L"CellTray",MB_ICONWARNING);
            break;
        case 9:
            if (copyReport())
                MessageBoxW(window,L"诊断信息已复制到剪贴板。粘贴到反馈前请先检查内容。",L"CellTray",MB_ICONINFORMATION);
            else MessageBoxW(window,L"无法写入剪贴板，请稍后重试。",L"CellTray",MB_ICONWARNING);
            break;
        case 10: openProject(L"/blob/main/COMPATIBILITY.md"); break;
        case 11: openProject(L"/issues/new/choose"); break;
        case 12: openProject(L""); break;
        case 5:
            if (state==StartupState::Conflict) {
                MessageBoxW(window,L"启动文件夹里已有其他程序的同名快捷方式 CellTray.lnk。请先检查该文件。",L"开机自启",MB_ICONWARNING);
            } else if (state==StartupState::Error || !link.set(state!=StartupState::On)) {
                MessageBoxW(window,L"无法修改开机自启。请检查当前用户的启动文件夹和访问权限。",L"外设电量",MB_ICONWARNING);
            }
            break;
    }
}

static void scrollBy(int delta) {
    panel.first=max(0,min(current.count-panel.rows,panel.first+delta));
    InvalidateRect(window,nullptr,FALSE);
}

static LRESULT CALLBACK proc(HWND w,UINT msg,WPARAM wp,LPARAM lp) {
    if (msg==taskbarCreated && taskbarCreated) {
        added=false;
        updateTray();
        return 0;
    }
    switch (msg) {
        case WM_POWERBROADCAST:
            if ((wp==PBT_APMRESUMEAUTOMATIC || wp==PBT_APMRESUMESUSPEND) && window)
                SetTimer(w,4,1500,nullptr);
            return TRUE;
        case WM_DISPLAYCHANGE:
        case WM_SETTINGCHANGE:
        case WM_THEMECHANGED:
            if (tray.hWnd) {
                updateTray();
                if (IsWindowVisible(w)) positionPanel(MonitorFromWindow(w,MONITOR_DEFAULTTONEAREST));
            }
            break;
        case WM_DEVICECHANGE:
            // Coalesce the interface notifications emitted by a composite USB receiver.
            if (wp==0x0007 && window) SetTimer(window,4,900,nullptr);
            return TRUE;
        case WM_TIMER:
            if (wp==1) refresh();
            else if (wp==2) { updateTray(); alerts.check(current,notifyLow); }
            else if (wp==3) { KillTimer(w,3); if (canRetry) refresh(false); }
            else if (wp==4 && !worker) { KillTimer(w,4); refresh(); }
            return 0;
        case ScanDone:
            if (worker) {
                WaitForSingleObject(worker,INFINITE);
                CloseHandle(worker);
                worker=nullptr;
                if (canRetry) {
                    for (int i=0;i<pending.count;++i) {
                        auto &d=pending.items[i];
                        if (!d.receiver || d.unsupported) continue;
                        bool previous=current.count==0;
                        for (int j=0;j<current.count;++j) {
                            const auto &old=current.items[j];
                            if (old.vid==d.vid && old.pid==d.pid && !old.receiver) previous=true;
                        }
                        if (previous) { SetTimer(w,3,2200,nullptr); break; }
                    }
                }
                current=pending;
                panel.busy=false;
                updateTray();
                alerts.check(current,notifyLow);
                if (IsWindowVisible(w)) layout();
            }
            return 0;
        case TrayEvent:
            if (!IsWindowEnabled(w)) {
                SetForegroundWindow(GetLastActivePopup(w));
                return 0;
            }
            if (lp==WM_LBUTTONUP) {
                if (IsWindowVisible(w)) hidePanel();
                else if (!dismissed || GetTickCount64()-dismissed>200) openPanel();
            } else if (lp==WM_RBUTTONUP) menu();
            else if (lp==NIN_BALLOONUSERCLICK) openPanel();
            return 0;
        case ShowPanel: openPanel(); return 0;
        case WM_ACTIVATE:
            if (LOWORD(wp)==WA_INACTIVE && !panel.pinned && IsWindowVisible(w)) {
                dismissed=GetTickCount64();
                hidePanel();
            }
            break;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC dc=BeginPaint(w,&ps);
            if (IsWindowVisible(w)) panel.paint(dc,current);
            EndPaint(w,&ps);
            return 0;
        }
        case WM_MOUSEMOVE: {
            int hover=panel.hit(GET_X_LPARAM(lp),GET_Y_LPARAM(lp));
            if (hover) SetCursor(LoadCursorW(nullptr,IDC_HAND));
            if (hover!=panel.hover) {
                panel.hover=hover;
                TRACKMOUSEEVENT track{sizeof track,TME_LEAVE,w,0};
                TrackMouseEvent(&track);
                InvalidateRect(w,nullptr,FALSE);
            }
            return 0;
        }
        case WM_MOUSELEAVE: panel.hover=0; InvalidateRect(w,nullptr,FALSE); return 0;
        case WM_LBUTTONUP:
            switch (panel.hit(GET_X_LPARAM(lp),GET_Y_LPARAM(lp))) {
                case 1: refresh(); break;
                case 2: panel.pinned=!panel.pinned; InvalidateRect(w,nullptr,FALSE); break;
                case 3: settings(); break;
                case 4: editAlerts(); break;
            }
            return 0;
        case WM_MOUSEWHEEL: scrollBy(-GET_WHEEL_DELTA_WPARAM(wp)/WHEEL_DELTA); return 0;
        case WM_KEYDOWN:
            if (wp==VK_ESCAPE) hidePanel();
            if (wp==VK_F5) refresh();
            if (wp==VK_OEM_COMMA && (GetKeyState(VK_CONTROL)&0x8000)) editAlerts();
            if (wp==VK_UP || wp==VK_DOWN) scrollBy(wp==VK_UP?-1:1);
            if (wp=='P') { panel.pinned=!panel.pinned; InvalidateRect(w,nullptr,FALSE); }
            return 0;
        case WM_CLOSE: hidePanel(); return 0;
        case WM_DESTROY:
            Shell_NotifyIconW(NIM_DELETE,&tray);
            if (tray.hIcon) DestroyIcon(tray.hIcon);
            releaseDrawing();
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(w,msg,wp,lp);
}

static bool start(HINSTANCE instance,bool show) {
    // The only input field is numeric.
    ImmDisableIME((DWORD)-1);
    alerts.load();
    WNDCLASSW wc{};
    wc.hInstance=instance;
    wc.lpfnWndProc=proc;
    wc.lpszClassName=ClassName;
    wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    if (!RegisterClassW(&wc)) return false;
    window=CreateWindowExW(WS_EX_TOOLWINDOW,ClassName,L"外设电量",WS_POPUP,0,0,0,0,
                           nullptr,nullptr,instance,nullptr);
    if (!window) return false;
    taskbarCreated=RegisterWindowMessageW(L"TaskbarCreated");
    tray.cbSize=sizeof tray;
    tray.hWnd=window;
    tray.uID=1;
    tray.uFlags=NIF_ICON|NIF_TIP|NIF_MESSAGE;
    tray.uCallbackMessage=TrayEvent;
    updateTray();
    SetTimer(window,1,60000,nullptr);
    if (show) openPanel(); else refresh();
    return true;
}

#ifndef CELLTRAY_TEST
int WINAPI WinMain(HINSTANCE instance,HINSTANCE,LPSTR args,int) {
    const bool show=!lstrcmpiA(args,"--show");
    Handle mutex(CreateMutexW(nullptr,FALSE,L"Local\\CellTray.Running.06F1A98F"));
    if (!mutex.valid()) return 1;
    if (GetLastError()==ERROR_ALREADY_EXISTS) {
        HWND other=FindWindowW(ClassName,nullptr);
        if (show && other) PostMessageW(other,ShowPanel,0,0);
        return 0;
    }
    if (!start(instance,show)) return 1;
    MSG msg;
    while (GetMessageW(&msg,nullptr,0,0)>0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}
#endif
