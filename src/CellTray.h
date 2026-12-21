#pragma once
#ifdef __APPLE__
#include "../macOS/Types.h"
#else
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0a00
#endif
#define UNICODE
#define _UNICODE
#include <windows.h>
#include <strsafe.h>
#include <stdint.h>

#endif

enum Kind { Mouse, Keyboard, Audio, Other };
struct Device {
    wchar_t name[128]{};
    Kind kind = Other;
    int level = -1;
    bool charging = false, receiver = false, bluetooth = false;
    const wchar_t *note = nullptr;
    bool cable = false, unsupported = false;
    WORD vid = 0, pid = 0;
    bool standard = false;
    bool estimated = false;
    GUID container{};
    BYTE slot = 0;
};
struct Snapshot {
    Device items[32];
    int count = 0;
    bool error = false;
    void add(const Device &d) {
        if (count == ARRAYSIZE(items)) return;
        int i = count++;
        while (i && (items[i - 1].receiver ? 4 : items[i - 1].kind) > (d.receiver ? 4 : d.kind)) {
            items[i] = items[i - 1];
            --i;
        }
        items[i] = d;
    }
};
#ifndef __APPLE__
struct Handle {
    HANDLE h;
    explicit Handle(HANDLE h): h(h) {}
    Handle(const Handle &) = delete;
    ~Handle() { if (valid()) CloseHandle(h); }
    bool valid() const { return h && h != INVALID_HANDLE_VALUE; }
};
void readHid(Snapshot &);
void readBluetooth(Snapshot &);
#endif
bool decodeUnified(Device &d, const BYTE *caps, const BYTE *status);
int estimateLogitech(int millivolts);
