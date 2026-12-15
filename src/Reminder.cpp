#include "Reminder.h"
#include "Drawing.h"
#include <dwmapi.h>

using namespace Gdiplus;

namespace {
constexpr int width=388,height=314;
constexpr int firstEdit=1001,firstSwitch=1021;
constexpr int row(int i) { return 74+i*60; }
constexpr const wchar_t *names[]={L"鼠标",L"键盘",L"耳机"};

struct Colors {
    bool dark;
    Color bg{dark?0xff21252d:0xfff4f7fa}, card{dark?0xff2e333c:0xffffffff};
    Color ink{dark?0xfff4f6fc:0xff182334}, muted{dark?0xffb0bdcd:0xff5d6c7e};
    Color border{dark?0xff444d5a:0xffdfe6ed}, edge{dark?0xff657283:0xffbdcbd6};
    Color accent{dark?0xff57dcbc:0xff007967}, pale{dark?0xff214942:0xffdff6f0};
    Color off{dark?0xff758397:0xff8896a7}, warning{dark?0xffffaa85:0xffb13c20};
};

ReminderEditor *editor(HWND w) {
    return reinterpret_cast<ReminderEditor*>(GetWindowLongPtrW(w,DWLP_USER));
}

void rounded(Graphics &g,int x,int y,int w,int h,int radius,Color fill,Color stroke) {
    GraphicsPath shape;
    int d=radius*2;
    shape.AddArc(x,y,d,d,180.f,90.f);
    shape.AddArc(x+w-d,y,d,d,270.f,90.f);
    shape.AddArc(x+w-d,y+h-d,d,d,0.f,90.f);
    shape.AddArc(x,y+h-d,d,d,90.f,90.f);
    shape.CloseFigure();
    SolidBrush brush(fill);
    Pen pen(stroke);
    g.FillPath(&brush,&shape);
    g.DrawPath(&pen,&shape);
}

void text(HDC dc,const ReminderEditor &e,const wchar_t *str,int left,int right,int cy,
          int size,int weight,Color color,UINT align=DT_LEFT) {
    auto font=CreateFontW(-e.px(size),0,0,0,weight,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Microsoft YaHei UI");
    auto prev=SelectObject(dc,font);
    RECT r{e.px(left),e.px(cy-13),e.px(right),e.px(cy+13)};
    SetBkMode(dc,TRANSPARENT);
    SetTextColor(dc,color.ToCOLORREF());
    DrawTextW(dc,str,-1,&r,DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX|align);
    SelectObject(dc,prev);
    DeleteObject(font);
}

void paintDialog(HWND w,HDC dest,const ReminderEditor &e) {
    if (!beginDrawing()) return;
    Colors c{e.night};
    auto state=readThresholds(w);
    HDC dc=CreateCompatibleDC(dest);
    auto image=CreateCompatibleBitmap(dest,e.px(width),e.px(height));
    auto old=SelectObject(dc,image);
    {
        Graphics g(dc);
        g.Clear(c.bg);
        g.ScaleTransform(e.dpi/96.f,e.dpi/96.f);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        rounded(g,17,44,354,180,12,c.card,c.border);
        Pen divider(c.border);
        for (int i=0;i<Other;++i) {
            int y=row(i);
            bool on=state.notify[i];
            if (i) g.DrawLine(&divider,34,y-30,354,y-30);
            SolidBrush circle(on?c.pale:c.bg);
            g.FillEllipse(&circle,32,y-18,36,36);
            auto saved=g.Save();
            g.TranslateTransform(50.f,REAL(y));
            Device d;
            d.kind=Kind(i);
            deviceSymbol(g,d,on?c.accent:c.off);
            g.Restore(saved);
            bool focused=GetFocus()==GetDlgItem(w,firstEdit+i);
            Color edge=!on?c.border:!state.percent[i]?c.warning:focused?c.accent:c.edge;
            rounded(g,174,y-16,80,32,7,on?c.card:c.bg,edge);
        }
    }
    text(dc,e,L"设备类型",33,150,23,13,400,c.muted);
    text(dc,e,L"提醒阈值",158,270,23,13,400,c.muted,DT_CENTER);
    text(dc,e,L"通知",292,368,23,13,400,c.muted,DT_CENTER);
    for (int i=0;i<Other;++i) {
        text(dc,e,names[i],80,165,row(i),15,600,state.notify[i]?c.ink:c.muted);
        text(dc,e,L"%",226,250,row(i),14,400,c.muted,DT_CENTER);
    }
    const wchar_t *hint=!state.valid()?L"请输入 1 到 100 的整数。":
                        !e.master?L"总开关已关闭，可在托盘右键菜单开启提醒。":
                        L"电量低于设定值时发送通知，可设置 1% 到 100%。";
    text(dc,e,hint,21,380,245,13,400,state.valid() && e.master?c.muted:c.warning);
    BitBlt(dest,0,0,e.px(width),e.px(height),dc,0,0,SRCCOPY);
    SelectObject(dc,old);
    DeleteObject(image);
    DeleteDC(dc);
}

// Retain native checkbox state, keyboard navigation and accessible names.
void paintButton(HWND w,HDC dc,const ReminderEditor &e) {
    if (!beginDrawing()) return;
    Colors c{e.night};
    int id=GetDlgCtrlID(w);
    bool focus=GetFocus()==w;
    bool pressed=SendMessageW(w,BM_GETSTATE,0,0)&BST_PUSHED;
    if (id>=firstSwitch) {
        bool on=SendMessageW(w,BM_GETCHECK,0,0)==BST_CHECKED;
        Graphics g(dc);
        g.Clear(c.card);
        g.ScaleTransform(e.dpi/96.f,e.dpi/96.f);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        Color track=on?c.accent:c.off;
        if (focus) rounded(g,1,1,50,30,15,c.card,c.accent);
        rounded(g,5,5,42,22,11,track,track);
        SolidBrush dot(on && e.night?c.bg:Color(0xffffffff));
        g.FillEllipse(&dot,on?28:8,8,pressed?17:16,16);
        return;
    }
    bool save=id==IDOK;
    Color fill=save?(!IsWindowEnabled(w)?c.off:pressed?c.muted:c.accent):pressed?c.pale:c.card;
    {
        Graphics g(dc);
        g.Clear(c.bg);
        g.ScaleTransform(e.dpi/96.f,e.dpi/96.f);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        if (focus) rounded(g,0,0,87,39,10,c.bg,c.accent);
        rounded(g,3,3,81,33,7,fill,save?fill:c.edge);
    }
    text(dc,e,save?L"保存":L"取消",0,88,20,14,save?600:400,save?(e.night?c.bg:Color(0xffffffff)):c.ink,DT_CENTER);
}

LRESULT CALLBACK buttonProc(HWND w,UINT msg,WPARAM wp,LPARAM lp) {
    auto e=editor(GetParent(w));
    if (msg==WM_ERASEBKGND) return TRUE;
    if (msg==WM_PAINT || msg==WM_PRINTCLIENT) {
        PAINTSTRUCT ps;
        auto dc=msg==WM_PAINT?BeginPaint(w,&ps):reinterpret_cast<HDC>(wp);
        paintButton(w,dc,*e);
        if (msg==WM_PAINT) EndPaint(w,&ps);
        return 0;
    }
    auto result=CallWindowProcW(e->buttonProc,w,msg,wp,lp);
    if (msg==WM_SETFOCUS || msg==WM_KILLFOCUS || msg==BM_SETCHECK || msg==BM_SETSTATE || msg==WM_ENABLE)
        InvalidateRect(w,nullptr,FALSE);
    return result;
}
} // namespace

int readPercent(HWND dialog,int control) {
    wchar_t digits[5];
    int length=GetDlgItemTextW(dialog,control,digits,ARRAYSIZE(digits));
    if (length>3) return 0;
    int result=0;
    for (int i=0;i<length;++i) {
        if (digits[i]<L'0' || digits[i]>L'9') return 0;
        result=result*10+(digits[i]-L'0');
    }
    return result<=100?result:0;
}

Thresholds readThresholds(HWND dialog) {
    Thresholds result;
    for (int i=0;i<Other;++i) {
        result.notify[i]=IsDlgButtonChecked(dialog,firstSwitch+i)==BST_CHECKED;
        result.percent[i]=readPercent(dialog,firstEdit+i);
        if (!result.notify[i] && !result.percent[i]) result.percent[i]=editor(dialog)->draft.percent[i];
    }
    return result;
}

static void initialize(HWND w,ReminderEditor &e) {
    e.dpi=GetDpiForWindow(w);
    DWORD night=e.night;
    DwmSetWindowAttribute(w,20,&night,sizeof night);
    RECT client,frame;
    GetClientRect(w,&client);
    GetWindowRect(w,&frame);
    int cx=e.px(width)+frame.right-frame.left-client.right;
    int cy=e.px(height)+frame.bottom-frame.top-client.bottom;
    SetWindowPos(w,nullptr,(frame.left+frame.right-cx)/2,(frame.top+frame.bottom-cy)/2,cx,cy,
                 SWP_NOZORDER|SWP_NOACTIVATE);
    Colors c{e.night};
    e.field=CreateSolidBrush(c.card.ToCOLORREF());
    e.inactive=CreateSolidBrush(c.bg.ToCOLORREF());
    e.numbers=CreateFontW(-e.px(16),0,0,0,600,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
    auto position=[&](int id,int x,int y,int a,int b,bool button) {
        auto child=GetDlgItem(w,id);
        if (button) {
            e.buttonProc=reinterpret_cast<WNDPROC>(SetWindowLongPtrW(child,GWLP_WNDPROC,reinterpret_cast<LONG_PTR>(buttonProc)));
        } else {
            SetWindowLongPtrW(child,GWL_STYLE,GetWindowLongPtrW(child,GWL_STYLE)&~WS_BORDER);
            SetWindowLongPtrW(child,GWL_EXSTYLE,GetWindowLongPtrW(child,GWL_EXSTYLE)&~WS_EX_CLIENTEDGE);
            SendMessageW(child,WM_SETFONT,reinterpret_cast<WPARAM>(e.numbers),FALSE);
        }
        SetWindowPos(child,nullptr,e.px(x),e.px(y),e.px(a),e.px(b),SWP_NOZORDER|SWP_NOACTIVATE|SWP_FRAMECHANGED);
    };
    for (int i=0;i<Other;++i) {
        position(firstSwitch+i,304,row(i)-16,52,32,true);
        position(firstEdit+i,181,row(i)-11,45,22,false);
        bool on=e.draft.notify[i];
        CheckDlgButton(w,firstSwitch+i,on?BST_CHECKED:BST_UNCHECKED);
        SetDlgItemInt(w,firstEdit+i,e.draft.percent[i],FALSE);
        EnableWindow(GetDlgItem(w,firstEdit+i),on);
    }
    position(IDCANCEL,192,262,88,40,true);
    position(IDOK,284,262,88,40,true);
    EnableWindow(GetDlgItem(w,IDOK),TRUE);
}

INT_PTR CALLBACK thresholdDialog(HWND w,UINT msg,WPARAM wp,LPARAM lp) {
    if (msg==WM_INITDIALOG) {
        SetWindowLongPtrW(w,DWLP_USER,lp);
        initialize(w,*editor(w));
        return TRUE;
    }
    auto e=editor(w);
    if (!e) return FALSE;
    switch (msg) {
        case WM_ERASEBKGND: return TRUE;
        case WM_PRINTCLIENT: paintDialog(w,reinterpret_cast<HDC>(wp),*e); return TRUE;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            auto dc=BeginPaint(w,&ps);
            paintDialog(w,dc,*e);
            EndPaint(w,&ps);
            return TRUE;
        }
        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORSTATIC: {
            auto dc=reinterpret_cast<HDC>(wp);
            Colors colors{e->night};
            bool active=IsWindowEnabled(reinterpret_cast<HWND>(lp));
            SetTextColor(dc,(active?colors.ink:colors.muted).ToCOLORREF());
            SetBkColor(dc,(active?colors.card:colors.bg).ToCOLORREF());
            return reinterpret_cast<INT_PTR>(active?e->field:e->inactive);
        }
        case WM_CLOSE: EndDialog(w,IDCANCEL); return TRUE;
        case WM_COMMAND: {
            int id=LOWORD(wp);
            if (id==IDCANCEL) { EndDialog(w,IDCANCEL); return TRUE; }
            if (id==IDOK) {
                auto next=readThresholds(w);
                if (next.valid()) {
                    e->draft=next;
                    EndDialog(w,IDOK);
                }
                return TRUE;
            }
            if (id>=firstSwitch && id<firstSwitch+Other && HIWORD(wp)==BN_CLICKED) {
                int i=id-firstSwitch;
                bool on=IsDlgButtonChecked(w,id)==BST_CHECKED;
                if (!on && !readPercent(w,firstEdit+i)) SetDlgItemInt(w,firstEdit+i,e->draft.percent[i],FALSE);
                EnableWindow(GetDlgItem(w,firstEdit+i),on);
            } else if (HIWORD(wp)!=EN_CHANGE && HIWORD(wp)!=EN_SETFOCUS && HIWORD(wp)!=EN_KILLFOCUS) return FALSE;
            EnableWindow(GetDlgItem(w,IDOK),readThresholds(w).valid());
            InvalidateRect(w,nullptr,FALSE);
            return TRUE;
        }
        case WM_NCDESTROY:
            DeleteObject(e->numbers);
            DeleteObject(e->field);
            DeleteObject(e->inactive);
            break;
    }
    return FALSE;
}
