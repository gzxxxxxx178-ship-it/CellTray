#pragma once
#include "CellTray.h"

struct Panel {
    bool pinned = false, dark = false, busy = false;
    int dpi = 96, first = 0, rows = 0, hover = 0;
    static constexpr int width = 356;
    int px(int n) const { return MulDiv(n,dpi,96); }
    int height() const { return 106 + (rows ? rows * 79 : 100); }
    int hit(int x, int y) const;
    void paint(HDC hdc, const Snapshot &s) const;
};
void releaseDrawing();
