#include "Panel.h"
#include "Drawing.h"

using namespace Gdiplus;
static ULONG_PTR token;

bool beginDrawing() {
    if (token) return true;
    GdiplusStartupInput input;
    return GdiplusStartup(&token,&input,nullptr)==Ok;
}

void releaseDrawing() {
    if (token) GdiplusShutdown(token);
    token = 0;
}

int Panel::hit(int x, int y) const {
    x = MulDiv(x,96,dpi);
    y = MulDiv(y,96,dpi);
    if (y >= 10 && y < 46 && x >= 276 && x < 342) return x < 309 ? 1 : 2;
    if (y > height()-43 && y < height()-7) {
        if (x>=248 && x<=341) return 3;
        if (x>=15 && x<=108) return 4;
    }
    return 0;
}

static void line(Graphics &g, Pen &p, int x1, int y1, int x2, int y2) {
    g.DrawLine(&p,x1,y1,x2,y2);
}

static void glyph(Graphics &g, const Device &d, int y, Color ink, Color track, Color tint) {
    auto save = g.Save();
    g.TranslateTransform(52.0f, REAL(y));
    Pen base(track, 3), ring(tint, 3);
    ring.SetLineCap(LineCapRound, LineCapRound, DashCapRound);
    g.DrawEllipse(&base, -21,-21,42,42);
    if (d.level == 100) g.DrawEllipse(&ring,-21,-21,42,42);
    else if (d.level > 0) g.DrawArc(&ring,-21,-21,42,42,-90.0f,3.6f*d.level);
    deviceSymbol(g,d,ink);
    g.Restore(save);
}

void deviceSymbol(Graphics &g,const Device &d,Color ink) {
    Pen p(ink,1.8f);
    p.SetLineCap(LineCapRound, LineCapRound, DashCapRound);
    switch (d.kind) {
        case Mouse:
            g.DrawArc(&p,-6,-9,12,12,180.0f,180.0f);
            g.DrawArc(&p,-6,-3,12,12,0.0f,180.0f);
            line(g,p,-6,-3,-6,3); line(g,p,6,-3,6,3); line(g,p,0,-5,0,-2);
            break;
        case Keyboard: {
            p.SetLineJoin(LineJoinRound);
            g.DrawRectangle(&p,-10,-7,20,14);
            SolidBrush dot(ink);
            for (int x=-6;x<=6;x+=4) for (int k=-3;k<=0;k+=3) g.FillEllipse(&dot,x-1,k-1,2,2);
            line(g,p,-4,3,4,3);
            break;
        }
        case Audio:
            g.DrawArc(&p,-8,-8,16,16,180.0f,180.0f);
            g.DrawRectangle(&p,-8,0,4,7); g.DrawRectangle(&p,4,0,4,7);
            break;
        default:
            if (!d.bluetooth) {
                g.DrawRectangle(&p,-6,-1,12,10);
                g.DrawRectangle(&p,-4,-8,8,7);
                line(g,p,-1,-5,-1,-4); line(g,p,1,-5,1,-4);
                break;
            }
            line(g,p,-6,-6,5,5); line(g,p,5,5,0,10); line(g,p,0,10,0,-10);
            line(g,p,0,-10,5,-5); line(g,p,5,-5,-6,6);
    }
}

void Panel::paint(HDC dest, const Snapshot &s) const {
    if (!beginDrawing()) return;
    const int w = px(width), h = px(height());
    HDC dc = CreateCompatibleDC(dest);
    HBITMAP surface = CreateCompatibleBitmap(dest,w,h);
    HGDIOBJ old = SelectObject(dc,surface);
    SetBkMode(dc,TRANSPARENT);
    const Color ink(dark ? 0xfff4f6fc : 0xff182334), muted(dark ? 0xffadb9ca : 0xff616d80);
    const Color teal(dark ? 0xff53dabb : 0xff009c7d), track(dark ? 0xff48515e : 0xffe2e9ed);
    const Color accent(dark ? 0xff70dcc4 : 0xff006e60);
    auto color = [&](int level) {
        if (level < 0) return muted;
        if (level <= 10) return Color(dark ? 0xffff857b : 0xffcb423c);
        if (level <= 25) return Color(dark ? 0xffffc65b : 0xffc17806);
        return teal;
    };
    {
        Graphics g(dc);
        g.Clear(Color(dark ? 0xff21252d : 0xfff4f7fa));
        g.ScaleTransform(dpi/96.f,dpi/96.f);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        GraphicsPath card;
        int bottom = height()-50;
        card.AddArc(15,56,20,20,180.f,90.f);
        card.AddArc(321,56,20,20,270.f,90.f);
        card.AddArc(321,bottom-20,20,20,0.f,90.f);
        card.AddArc(15,bottom-20,20,20,90.f,90.f);
        card.CloseFigure();
        SolidBrush paper(Color(dark ? 0xff2e333c : 0xffffffff));
        Pen border(Color(dark ? 0xff404650 : 0xffdfe5ec),1);
        g.FillPath(&paper,&card); g.DrawPath(&border,&card);
        if (hover) {
            SolidBrush bg(Color(dark ? 0xff38434f : 0xffe2eaf1));
            if (hover == 3 || hover == 4) g.FillRectangle(&bg,hover==3?248:15,height()-41,93,32);
            else g.FillEllipse(&bg,hover == 1 ? 276 : 309,12,32,32);
        }
        Pen p(busy ? teal : ink,1.6f);
        p.SetLineCap(LineCapRound, LineCapRound, DashCapRound);
        g.DrawArc(&p,285,21,14,14,195.f,142.f);
        g.DrawArc(&p,285,21,14,14,15.f,142.f);
        line(g,p,285,21,285,26); line(g,p,285,26,290,26);
        line(g,p,299,35,299,30); line(g,p,299,30,294,30);
        if (pinned) {
            p.SetColor(teal);
            line(g,p,321,21,329,21); line(g,p,322,21,322,27); line(g,p,328,21,328,27);
            line(g,p,322,27,319,30); line(g,p,319,30,331,30); line(g,p,331,30,328,27);
            line(g,p,325,30,325,36);
        } else {
            p.SetColor(ink);
            line(g,p,326,21,332,27); line(g,p,327,22,322,26); line(g,p,322,26,319,26);
            line(g,p,319,26,327,34); line(g,p,327,34,327,31); line(g,p,327,31,331,26);
            line(g,p,323,30,318,35);
        }
        p.SetColor(accent);
        int y = height()-25;
        line(g,p,326,y-4,330,y); line(g,p,330,y,326,y+4);
        g.DrawArc(&p,26,y-7,10,10,180.f,180.f);
        line(g,p,26,y-2,26,y+1); line(g,p,36,y-2,36,y+1);
        line(g,p,26,y+1,24,y+4); line(g,p,36,y+1,38,y+4);
        line(g,p,24,y+4,38,y+4);
        g.DrawArc(&p,29,y+4,4,4,0.f,180.f);
        for (int i=0; i<rows; ++i) {
            int cy=96+i*79;
            auto &d=s.items[i+first];
            if (i) line(g,border,31,cy-40,325,cy-40);
            glyph(g,d,cy,d.receiver ? muted : ink,track,color(d.level));
        }
        if (rows && rows < s.count) {
            Pen bar(muted,3);
            bar.SetLineCap(LineCapRound,LineCapRound,DashCapRound);
            int span = rows * 79 - 24;
            line(g,bar,335,68+span*first/s.count,335,68+span*(first+rows)/s.count);
        }
    }

    auto text = [&](const wchar_t *str, int x, int y, int right, int size, Color c, int weight=400, UINT align=DT_LEFT) {
        auto font = CreateFontW(-px(size),0,0,0,weight,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,
                                size >= 20 ? L"Segoe UI" : L"Microsoft YaHei UI");
        auto prev = SelectObject(dc,font);
        SetTextColor(dc,RGB(c.GetR(),c.GetG(),c.GetB()));
        RECT r{px(x),px(y-16),px(right),px(y+16)};
        DrawTextW(dc,str,-1,&r,DT_NOPREFIX | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | align);
        SelectObject(dc,prev);
        DeleteObject(font);
    };
    text(L"外设电量",20,28,270,17,ink,700);
    if (!rows) {
        text(busy ? L"正在读取外设电量…" : L"未发现支持的设备",22,busy ? 106 : 93,334,14,ink,700,DT_CENTER);
        if (!busy) text(L"连接蓝牙设备或插入兼容的无线接收器后刷新",18,119,338,12,muted,400,DT_CENTER);
    }
    for (int i=0;i<rows;++i) {
        auto &d=s.items[i+first];
        int cy=96+i*79;
        text(d.name,88,cy-11,248,14,ink,600);
        wchar_t sub[64];
        StringCchPrintfW(sub,64,L"%ls%ls", d.bluetooth ? L"蓝牙" : d.standard ? L"HID" : d.cable ? L"USB" : L"2.4 GHz",
            d.charging ? L"  ·  充电中" : d.level<0 && !d.note ? L"  ·  未提供电量" : L"");
        if (d.unsupported) StringCchPrintfW(sub,64,L"%04X:%04X  ·  暂不支持电量",d.vid,d.pid);
        else if (d.receiver) StringCchPrintfW(sub,64,L"%04X:%04X  ·  设备未响应",d.vid,d.pid);
        else if (d.estimated) StringCchCatW(sub,64,L"  ·  估算");
        text(sub,88,cy+12,280,12,muted);
        wchar_t value[10];
        if (d.level >= 0) StringCchPrintfW(value,10,L"%d%%",d.level);
        text(d.level >= 0 ? value : d.note ? d.note : L"—",250,cy,325,d.level < 0 ? 15 : 22,
             d.level <= 25 ? color(d.level) : ink,600,DT_RIGHT);
    }
    text(L"提醒设置",46,height()-25,108,12,accent);
    if (busy && rows) text(L"正在刷新…",110,height()-25,246,12,muted,400,DT_CENTER);
    else if (s.error) text(L"部分设备读取失败",110,height()-25,246,12,muted,400,DT_CENTER);
    text(L"蓝牙和设备",250,height()-25,318,12,accent,400,DT_RIGHT);
    BitBlt(dest,0,0,w,h,dc,0,0,SRCCOPY);
    SelectObject(dc,old);
    DeleteObject(surface);
    DeleteDC(dc);
}
