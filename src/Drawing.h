#pragma once
#include "CellTray.h"
#include <gdiplus.h>

bool beginDrawing();
void deviceSymbol(Gdiplus::Graphics &g,const Device &d,Gdiplus::Color ink);
