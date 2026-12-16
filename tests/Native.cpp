#define CELLTRAY_TEST
#include "../src/Tray.cpp"
#include <stdio.h>
#include "../src/Protocols.h"
#include <psapi.h>

#define CHECK(expr) do { if (!(expr)) { fprintf(stderr,"Failed: %s at line %d\n",#expr,__LINE__); return 1; } } while(0)

#include "Protocols.h"

static int startupTests() {
    StartupLink installed;
    CHECK(installed.locate());
    // Inspect the installed shortcut without writing to the actual Startup folder.
    wchar_t real[MAX_PATH]{};
    CHECK(GetFullPathNameW(L"dist\\CellTray.exe",MAX_PATH,real,nullptr));
    StringCchCopyW(installed.target,MAX_PATH,real);
    printf("Existing dist startup link: %s\n",installed.state()==StartupState::On ? "checked" : "not checked");

    wchar_t folder[MAX_PATH]{};
    StringCchPrintfW(folder,MAX_PATH,L"build\\Startup Test %lu",GetCurrentProcessId());
    CHECK(CreateDirectoryW(folder,nullptr));
    auto link=StartupLink{};
    CHECK(GetFullPathNameW(folder,MAX_PATH,link.path,nullptr));
    CHECK(SUCCEEDED(StringCchCatW(link.path,MAX_PATH,L"\\CellTray.lnk")));
    CHECK(GetModuleFileNameW(nullptr,link.target,MAX_PATH));
    CHECK(link.state()==StartupState::Off);
    auto menu=makeMenu(link.state());
    CHECK(menu && (GetMenuState(menu,5,MF_BYCOMMAND)&MF_CHECKED)==0);
    wchar_t label[32]{};
    CHECK(GetMenuStringW(menu,5,label,32,MF_BYCOMMAND)>0 && !wcscmp(label,L"开机自启"));
    DestroyMenu(menu);
    CHECK(link.set(true) && link.state()==StartupState::On);
    menu=makeMenu(link.state());
    CHECK(menu && (GetMenuState(menu,5,MF_BYCOMMAND)&MF_CHECKED));
    DestroyMenu(menu);
    auto moved=link;
    StringCchCopyW(moved.target,MAX_PATH,real);
    CHECK(moved.state()==StartupState::Moved);
    CHECK(moved.set(true) && moved.state()==StartupState::On);
    CHECK(moved.set(false) && moved.state()==StartupState::Off);
    CHECK(CreateDirectoryW(link.path,nullptr));
    CHECK(link.state()==StartupState::Conflict && !link.set(true) && !link.set(false));
    CHECK(RemoveDirectoryW(link.path) && RemoveDirectoryW(folder));
    puts("PASS: startup toggle, menu checkmark, relocation and conflict checks");
    return 0;
}

static bool complete() {
    auto until=GetTickCount64()+12000;
    while (worker && GetTickCount64()<until) {
        MsgWaitForMultipleObjects(0,nullptr,FALSE,100,QS_ALLINPUT);
        MSG msg;
        while (PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) {
            TranslateMessage(&msg); DispatchMessageW(&msg);
        }
    }
    return !worker;
}

static void report(const char *label) {
    PROCESS_MEMORY_COUNTERS_EX m{};
    GetProcessMemoryInfo(GetCurrentProcess(),(PROCESS_MEMORY_COUNTERS*)&m,sizeof m);
    DWORD handles=0;
    GetProcessHandleCount(GetCurrentProcess(),&handles);
    printf("%s: WS=%llu KiB private bytes=%llu KiB handles=%lu GDI=%lu USER=%lu\n",label,
        m.WorkingSetSize/1024,m.PrivateUsage/1024,handles,GetGuiResources(GetCurrentProcess(),0),GetGuiResources(GetCurrentProcess(),1));
}

static void preview(const wchar_t *path, const Snapshot &s, bool night,HWND dialog=nullptr) {
    Panel sample;
    sample.dpi=192;
    sample.dark=night;
    sample.rows=min(5,s.count);
    int w=sample.px(sample.width),h=sample.px(sample.height());
    if (dialog) {
        RECT r;
        GetClientRect(dialog,&r);
        w=r.right; h=r.bottom;
    }
    auto dc=GetDC(nullptr);
    BITMAPINFO info{};
    info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth=w; info.bmiHeader.biHeight=h;
    info.bmiHeader.biPlanes=1; info.bmiHeader.biBitCount=32;
    void *pixels=nullptr;
    auto image=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&pixels,nullptr,0);
    auto dest=CreateCompatibleDC(dc);
    auto old=SelectObject(dest,image);
    if (dialog) {
        ShowWindow(dialog,SW_SHOWNOACTIVATE);
        RedrawWindow(dialog,nullptr,nullptr,RDW_INVALIDATE|RDW_UPDATENOW|RDW_ALLCHILDREN);
        auto source=GetDC(dialog);
        BitBlt(dest,0,0,w,h,source,0,0,SRCCOPY);
        ReleaseDC(dialog,source);
        ShowWindow(dialog,SW_HIDE);
    } else sample.paint(dest,s);
    GdiFlush();
    BITMAPFILEHEADER hdr{0x4D42,DWORD(54+4*w*h),0,0,54};
    FILE *f=_wfopen(path,L"wb");
    if(f) {
        fwrite(&hdr,1,sizeof hdr,f);
        fwrite(&info,1,sizeof info.bmiHeader,f);
        fwrite(pixels,4,w*h,f);
        fclose(f);
    }
    SelectObject(dest,old);
    DeleteObject(image);
    DeleteDC(dest);
    ReleaseDC(nullptr,dc);
    releaseDrawing();
}

static INT_PTR CALLBACK exerciseDialog(HWND w,UINT msg,WPARAM wp,LPARAM lp) {
    if (msg==WM_INITDIALOG) {
        auto result=thresholdDialog(w,msg,wp,lp);
        PostMessageW(w,WM_APP+10,0,0);
        return result;
    }
    if (msg==WM_APP+10) {
        SetDlgItemInt(w,1002,42,FALSE);
        SendDlgItemMessageW(w,1022,BM_CLICK,0,0);
        auto e=reinterpret_cast<ReminderEditor*>(GetWindowLongPtrW(w,DWLP_USER));
        SendDlgItemMessageW(w,e->night?IDCANCEL:IDOK,BM_CLICK,0,0);
        return TRUE;
    }
    return thresholdDialog(w,msg,wp,lp);
}

static int alertTests() {
    ReminderEditor modal{};
    modal.night=true;
    CHECK(DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(102),nullptr,exerciseDialog,
                          reinterpret_cast<LPARAM>(&modal))==IDCANCEL);
    CHECK(modal.draft.percent[Keyboard]==20 && modal.draft.notify[Keyboard]);
    modal.night=false;
    CHECK(DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(102),nullptr,exerciseDialog,
                          reinterpret_cast<LPARAM>(&modal))==IDOK);
    CHECK(modal.draft.percent[Keyboard]==42 && !modal.draft.notify[Keyboard]);
    DWORD handles=GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS);
    for (int i=0;i<5;++i) {
        modal.night=true;
        CHECK(DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(102),nullptr,exerciseDialog,
                              reinterpret_cast<LPARAM>(&modal))==IDCANCEL);
    }
    printf("Dialog GDI handles before=%lu after=%lu\n",handles,GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS));
    CHECK(GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS)<=handles+1);
    ReminderEditor editor{{{20,15,30}}};
    auto &draft=editor.draft;
    HWND dialog=CreateDialogParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(102),nullptr,thresholdDialog,
                                   reinterpret_cast<LPARAM>(&editor));
    CHECK(dialog && readPercent(dialog,1001)==20 && readPercent(dialog,1002)==15 && readPercent(dialog,1003)==30);
    wchar_t label[64];
    CHECK(GetWindowTextW(dialog,label,64) && !wcscmp(label,L"低电量提醒"));
    auto valid=[&](const wchar_t *text,int expected) {
        SetDlgItemTextW(dialog,1001,text);
        return readPercent(dialog,1001)==expected && !!IsWindowEnabled(GetDlgItem(dialog,IDOK))==(expected!=0);
    };
    CHECK(valid(L"",0) && valid(L"0",0) && valid(L"1",1) && valid(L"100",100));
    CHECK(valid(L"101",0) && valid(L"1000",0) && valid(L"2a",0) && valid(L"35",35));
    SetDlgItemTextW(dialog,1002,L"0");
    SetDlgItemTextW(dialog,1003,L"110");
    SetDlgItemTextW(dialog,1002,L"15");
    CHECK(!IsWindowEnabled(GetDlgItem(dialog,IDOK)));
    SetDlgItemTextW(dialog,1003,L"30");
    CHECK(IsWindowEnabled(GetDlgItem(dialog,IDOK)));
    CHECK(draft.percent[Mouse]==20);
    for (int i=0;i<Other;++i) {
        CHECK(IsDlgButtonChecked(dialog,1021+i)==BST_CHECKED);
        SendDlgItemMessageW(dialog,1021+i,BM_CLICK,0,0);
        CHECK(!readThresholds(dialog).notify[i] && !IsWindowEnabled(GetDlgItem(dialog,1001+i)));
        CHECK(draft.notify[i]);
        if (i==Keyboard) preview(L"build/reminders.bmp",Snapshot{},false,dialog);
        SendDlgItemMessageW(dialog,1021+i,BM_CLICK,0,0);
        CHECK(readThresholds(dialog).notify[i] && IsWindowEnabled(GetDlgItem(dialog,1001+i)));
    }
    SetDlgItemTextW(dialog,1003,L"");
    SendDlgItemMessageW(dialog,1023,BM_CLICK,0,0);
    CHECK(IsWindowEnabled(GetDlgItem(dialog,IDOK)) && readPercent(dialog,1003)==30);
    SendDlgItemMessageW(dialog,1023,BM_CLICK,0,0);
    draft=readThresholds(dialog);
    CHECK(draft.percent[Mouse]==35 && draft.percent[Keyboard]==15 && draft.percent[Audio]==30);
    CHECK(DestroyWindow(dialog));
    ReminderEditor night{draft,false,true};
    night.draft.notify[Audio]=false;
    dialog=CreateDialogParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(102),nullptr,thresholdDialog,
                              reinterpret_cast<LPARAM>(&night));
    CHECK(dialog && !IsWindowEnabled(GetDlgItem(dialog,1003)) && IsWindowEnabled(GetDlgItem(dialog,IDOK)));
    preview(L"build/reminders-dark.bmp",Snapshot{},true,dialog);
    CHECK(DestroyWindow(dialog));

    wchar_t key[100];
    StringCchPrintfW(key,100,L"Software\\CellTrayTest-%lu-%llu",GetCurrentProcessId(),GetTickCount64());
    HKEY test;
    DWORD disposition;
    CHECK(RegCreateKeyExW(HKEY_CURRENT_USER,key,0,nullptr,REG_OPTION_VOLATILE,KEY_READ|KEY_WRITE,
                          nullptr,&test,&disposition)==ERROR_SUCCESS && disposition==REG_CREATED_NEW_KEY);
    alerts.load(key);
    CHECK(alerts.enabled);
    for (int v:alerts.thresholds.percent) CHECK(v==20);
    DWORD legacy=27;
    CHECK(RegSetValueExW(test,LowBattery::legacyKey,0,REG_DWORD,(const BYTE*)&legacy,sizeof legacy)==ERROR_SUCCESS);
    alerts.load(key);
    for (int v:alerts.thresholds.percent) CHECK(v==27);
    BYTE oldValues[]={12,15,32};
    CHECK(RegSetValueExW(test,LowBattery::thresholdsKey,0,REG_BINARY,oldValues,sizeof oldValues)==ERROR_SUCCESS);
    RegCloseKey(test);
    alerts.load(key);
    for (int i=0;i<Other;++i) CHECK(alerts.thresholds.percent[i]==oldValues[i] && alerts.thresholds.notify[i]);
    CHECK(alerts.setThresholds(Thresholds{},key));
    auto menu=makeMenu(StartupState::Off);
    CHECK(GetMenuStringW(menu,6,label,64,MF_BYCOMMAND) && !wcscmp(label,L"低电量提醒"));
    CHECK(GetMenuState(menu,6,MF_BYCOMMAND)&MF_CHECKED);
    DestroyMenu(menu);

    static int calls=0;
    static wchar_t body[256];
    static bool accept=true;
    auto send=[](const wchar_t *text) {
        ++calls;
        StringCchCopyW(body,256,text);
        return accept;
    };
    Snapshot scan;
    scan.add(Device{L"Mouse",Mouse,20});
    scan.add(Device{L"Keys",Keyboard,-1});
    scan.add(Device{L"Audio",Audio,100});
    alerts.check(scan,send);
    CHECK(!calls);
    auto &mouse=scan.items[0];
    mouse.level=19;
    accept=false;
    alerts.check(scan,send);
    accept=true;
    alerts.check(scan,send);
    CHECK(calls==2 && wcsstr(body,L"Mouse") && wcsstr(body,L"19%"));
    alerts.check(Snapshot{},send);
    mouse.level=-1;
    alerts.check(scan,send);
    mouse.level=5;
    alerts.check(scan,send);
    CHECK(calls==2);
    mouse.level=20;
    alerts.check(scan,send);
    mouse.level=18;
    scan.items[1].level=0;
    scan.items[2].level=12;
    alerts.check(scan,send);
    CHECK(calls==3 && wcsstr(body,L"18%") && wcsstr(body,L"Keys") && wcsstr(body,L"0%") && wcsstr(body,L"Audio"));
    scan.add(mouse);
    alerts.check(scan,send);
    CHECK(calls==3);
    scan.items[1].container.Data1=1;
    alerts.check(scan,send);
    CHECK(calls==4);
    CHECK(alerts.setEnabled(false,key) && alerts.setThresholds(draft,key));
    CHECK(!alerts.setThresholds({{35,0,30}},key) && !alerts.setThresholds({{35,15,101}},key));
    alerts=LowBattery{};
    alerts.load(key);
    CHECK(!alerts.enabled && alerts.thresholds.percent[Mouse]==35 &&
          alerts.thresholds.percent[Keyboard]==15 && alerts.thresholds.percent[Audio]==30);
    menu=makeMenu(StartupState::On);
    CHECK(!(GetMenuState(menu,6,MF_BYCOMMAND)&MF_CHECKED));
    CHECK(GetMenuStringW(menu,7,label,64,MF_BYCOMMAND) && wcsstr(label,L"鼠标 35%") &&
          wcsstr(label,L"键盘 15%") && wcsstr(label,L"耳机 30%"));
    DestroyMenu(menu);
    alerts.check(scan,send);
    CHECK(calls==4 && alerts.setEnabled(true,key));
    scan=Snapshot{};
    scan.add(Device{L"Mouse",Mouse,35});
    scan.add(Device{L"Keys",Keyboard,15});
    scan.add(Device{L"Audio",Audio,30});
    scan.add(Device{L"Unknown",Other,1});
    alerts.check(scan,send);
    CHECK(calls==4);
    for (int i=0;i<3;++i) scan.items[i].level=25;
    alerts.check(scan,send);
    alerts.check(scan,send);
    CHECK(calls==5 && wcsstr(body,L"Mouse") && wcsstr(body,L"Audio") && !wcsstr(body,L"Keys"));
    scan.items[1].level=14;
    alerts.check(scan,send);
    CHECK(calls==6 && wcsstr(body,L"Keys") && !wcsstr(body,L"Mouse") && !wcsstr(body,L"Audio"));
    CHECK(alerts.setThresholds({{35,15,25}},key));
    alerts.check(scan,send);
    CHECK(calls==6);
    scan.items[2].level=24;
    alerts.check(scan,send);
    CHECK(calls==7 && wcsstr(body,L"Audio") && !wcsstr(body,L"Mouse") && !wcsstr(body,L"Keys"));
    auto rules=alerts.thresholds;
    rules.notify[Keyboard]=false;
    CHECK(alerts.setThresholds(rules,key));
    alerts.check(scan,send);
    CHECK(calls==7);
    menu=makeMenu(StartupState::On);
    CHECK(GetMenuStringW(menu,7,label,64,MF_BYCOMMAND) && wcsstr(label,L"键盘 关"));
    DestroyMenu(menu);
    rules.notify[Keyboard]=true;
    CHECK(alerts.setThresholds(rules,key));
    alerts.check(scan,send);
    CHECK(calls==8 && wcsstr(body,L"Keys") && !wcsstr(body,L"Mouse") && !wcsstr(body,L"Audio"));
    for (int mask=0;mask<8;++mask) {
        for (int i=0;i<Other;++i) rules.notify[i]=(mask&(1<<i))!=0;
        CHECK(alerts.setThresholds(rules,key) && alerts.setEnabled(false,key));
        alerts.load(key);
        CHECK(!alerts.enabled && alerts.thresholds.percent[Keyboard]==15);
        int before=calls;
        alerts.check(scan,send);
        CHECK(calls==before && alerts.setEnabled(true,key));
        alerts.check(scan,send);
        CHECK(calls==before+(mask!=0));
        if (mask) {
            CHECK(!!wcsstr(body,L"Mouse")==rules.notify[Mouse]);
            CHECK(!!wcsstr(body,L"Keys")==rules.notify[Keyboard]);
            CHECK(!!wcsstr(body,L"Audio")==rules.notify[Audio]);
        }
    }
    CHECK(RegDeleteKeyW(HKEY_CURRENT_USER,key)==ERROR_SUCCESS);
    alerts=LowBattery{};
    puts("Alert dialog, menu, preferences, threshold, grouping, recovery and retries passed.");
    return 0;
}

static int supportTests() {
    wchar_t report[4096];
    Snapshot scan;
    formatReport(scan,report);
    CHECK(wcsstr(report,L"CellTray v" CELLTRAY_VERSION) && wcsstr(report,L"未发现设备"));
    Device d{L"Private device name",Mouse,78};
    d.vid=0x046d; d.pid=0xc547;
    d.container.Data1=0xdeadbeef;
    d.note=L"Private note";
    scan.add(d);
    d.bluetooth=true; d.kind=Audio; d.vid=0xfefe; d.level=-1;
    scan.add(d);
    d.bluetooth=false; d.unsupported=true; d.receiver=true; d.vid=0x1234;
    for (int i=2;i<32;++i) scan.add(d);
    scan.error=true;
    formatReport(scan,report);
    CHECK(wcsstr(report,L"046D:C547") && wcsstr(report,L"蓝牙") && wcsstr(report,L"未适配"));
    CHECK(!wcsstr(report,L"Private") && !wcsstr(report,L"FEFE") && !wcsstr(report,L"78%"));
    CHECK(!wcsstr(report,L"DEADBEEF") && !wcsstr(report,L"deadbeef") && wcsstr(report,L"部分设备读取失败"));
    auto menu=makeMenu(StartupState::Off);
    wchar_t label[64];
    CHECK(GetMenuStringW(menu,8,label,64,MF_BYCOMMAND) && !wcscmp(label,L"发送测试通知"));
    auto help=GetSubMenu(menu,GetMenuItemCount(menu)-2);
    CHECK(help && GetMenuStringW(help,0,label,64,MF_BYPOSITION) && wcsstr(label,L"v" CELLTRAY_VERSION));
    CHECK(GetMenuStringW(help,9,label,64,MF_BYCOMMAND) && wcsstr(label,L"诊断"));
    DestroyMenu(menu);
    Panel p;
    for (int dpi=96;dpi<=192;dpi+=24) {
        p.dpi=dpi;
        for (p.rows=0;p.rows<=5;++p.rows) {
            int y=p.px(p.height()-25);
            CHECK(p.hit(p.px(65),y)==4 && p.hit(p.px(292),y)==3 && !p.hit(p.px(175),y));
        }
    }
    puts("PASS: report privacy, menus and scaled panel hit targets");
    return 0;
}

int main(int argc,char **argv) {
    if (argc==2 && !strcmp(argv[1],"--test-alerts")) return alertTests();
    if (argc==2 && !strcmp(argv[1],"--test-notification")) {
        CHECK(start(GetModuleHandleW(nullptr),false));
        alerts.enabled=false;
        CHECK(complete() && added && !IsWindowVisible(window));
        CHECK(testNotification());
        puts("Windows shell accepted the test notification.");
        for (int i=0;i<60;++i) {
            MSG msg;
            while (PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
            Sleep(100);
        }
        DestroyWindow(window);
        return 0;
    }
    CHECK(supportTests()==0);
    CHECK(alertTests()==0);
    CHECK(startupTests()==0);
    CHECK(protocolTests()==0);
    Device d;
    BYTE caps[20]{}, r[20]{};
    caps[5]=3; r[4]=89; r[6]=1;
    CHECK(decodeUnified(d,caps,r) && d.level==89 && d.charging);
    r[4]=255;
    CHECK(!decodeUnified(d,caps,r));
    d=Device{};
    caps[5]=1; r[5]=4;
    CHECK(decodeUnified(d,caps,r) && d.level==-1 && d.note);
    CHECK(start(GetModuleHandleW(nullptr),false));
    alerts.enabled=false;
    CHECK(complete() && !IsWindowVisible(window) && added && tray.hIcon);
    char tip[600];
    WideCharToMultiByte(CP_UTF8,0,tray.szTip,-1,tip,sizeof tip,nullptr,nullptr);
    puts(tip);
    report("Silent launch");
    proc(window,WM_THEMECHANGED,0,0);
    proc(window,WM_DISPLAYCHANGE,0,0);
    CHECK(added && !IsWindowVisible(window));
    proc(window,WM_POWERBROADCAST,PBT_APMRESUMEAUTOMATIC,0);
    proc(window,WM_POWERBROADCAST,PBT_APMRESUMESUSPEND,0);
    auto until=GetTickCount64()+4000;
    bool resumed=false;
    while (!resumed && GetTickCount64()<until) {
        MSG msg;
        if (PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) {
            if (msg.hwnd==window && msg.message==WM_TIMER && msg.wParam==4) resumed=true;
            DispatchMessageW(&msg);
        } else Sleep(10);
    }
    CHECK(resumed && worker && complete() && !IsWindowVisible(window));
    puts("PASS: tray remains hidden on theme changes and refreshes after resume");
    for(int i=0;i<4;++i) {
        proc(window,WM_TIMER,1,0);
        CHECK(complete() && !IsWindowVisible(window));
    }
    report("After timer refreshes");
    proc(window,TrayEvent,1,WM_LBUTTONUP);
    CHECK(IsWindowVisible(window));
    CHECK(complete());
    UpdateWindow(window);
    RECT rect;
    GetWindowRect(window,&rect);
    CHECK(abs(rect.right-area.right+panel.px(10))<=1 && abs(rect.bottom-area.bottom+panel.px(10))<=1);
    CHECK(panel.rows==min(current.count,5));
    report("Panel open");
    proc(window,WM_LBUTTONUP,0,MAKELPARAM(panel.px(325),panel.px(28)));
    CHECK(panel.pinned);
    proc(window,TrayEvent,1,WM_LBUTTONUP);
    CHECK(!IsWindowVisible(window) && !panel.pinned);
    report("Panel closed");
    preview(L"build/live.bmp",current,false);
    Snapshot demo;
    demo.add(Device{L"PRO X Wireless",Mouse,84});
    demo.add(Device{L"达尔优无线键盘",Keyboard,79});
    Device audio{L"蓝牙耳机",Audio,18};
    audio.bluetooth=true;
    demo.add(audio);
    preview(L"build/example.bmp",demo,false);
    preview(L"build/example-dark.bmp",demo,true);
    Snapshot fake;
    fake.add(Device{L"Bluetooth headset",Audio,12});
    fake.items[0].bluetooth=true;
    fake.add(Device{L"Example keyboard",Keyboard,100,true});
    Device unknown{L"USB 2.4G Receiver",Other,-1,false,true};
    unknown.unsupported=true;
    unknown.vid=0x1234; unknown.pid=0x5678;
    fake.add(unknown);
    preview(L"build/dark.bmp",fake,true);
    for(int i=0;i<12;++i) {
        openPanel(); UpdateWindow(window); hidePanel();
        CHECK(complete());
    }
    report("12 open/close cycles");
    DestroyWindow(window);
    puts("PASS");
    return 0;
}
