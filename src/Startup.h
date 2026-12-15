#pragma once
#include "CellTray.h"

enum class StartupState { Off, On, Moved, Conflict, Error };

struct StartupLink {
    wchar_t path[MAX_PATH]{};
    wchar_t target[MAX_PATH]{};
    bool locate();
    StartupState state() const;
    bool set(bool enabled) const;
};
