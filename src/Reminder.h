#pragma once
#include "Alerts.h"

struct ReminderEditor {
    Thresholds draft;
    bool master=true, night=false;
    int dpi=96;
    HFONT numbers=nullptr;
    HBRUSH field=nullptr, inactive=nullptr;
    WNDPROC buttonProc=nullptr;
    int px(int n) const { return MulDiv(n,dpi,96); }
};
int readPercent(HWND dialog,int control);
Thresholds readThresholds(HWND dialog);
INT_PTR CALLBACK thresholdDialog(HWND dialog,UINT msg,WPARAM wp,LPARAM lp);
