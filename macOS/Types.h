#pragma once
#include <cstdint>
#include <cstring>
#include <cwchar>
using BYTE = uint8_t;
using WORD = uint16_t;
using USHORT = uint16_t;
using DWORD = uint32_t;
using ULONG = uint32_t;
using LONG = int32_t;
struct GUID { uint8_t bytes[16]; };
#define ARRAYSIZE(a) (sizeof(a)/sizeof((a)[0]))
inline void StringCchCopyW(wchar_t *dst, size_t n, const wchar_t *src) {
    if (n) { std::wcsncpy(dst, src, n-1); dst[n-1]=0; }
}
