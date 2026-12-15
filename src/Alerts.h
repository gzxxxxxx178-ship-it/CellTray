#pragma once
#include "CellTray.h"

struct Thresholds {
    int percent[Other]{20,20,20};
    bool notify[Other]{true,true,true};

    bool valid() const {
        for (int value:percent) if (value<1 || value>100) return false;
        return true;
    }
};

struct LowBattery {
    static constexpr auto path=L"Software\\CellTray";
    static constexpr auto enabledKey=L"LowBatteryEnabled";
    static constexpr auto legacyKey=L"LowBatteryThreshold";
    static constexpr auto thresholdsKey=L"LowBatteryThresholds";
    bool enabled=true;
    Thresholds thresholds;

    void load(const wchar_t *key=path) {
        DWORD value, size=sizeof value;
        enabled=RegGetValueW(HKEY_CURRENT_USER,key,enabledKey,RRF_RT_REG_DWORD,nullptr,&value,&size)
                !=ERROR_SUCCESS || value!=0;
        // Older versions used one percentage for every kind.
        size=sizeof value;
        int fallback=RegGetValueW(HKEY_CURRENT_USER,key,legacyKey,RRF_RT_REG_DWORD,nullptr,&value,&size)
                     ==ERROR_SUCCESS && value>=1 && value<=100 ? int(value) : 20;
        // The original three-byte format has no switches. All three default to on.
        BYTE values[2*Other]{};
        size=sizeof values;
        bool loaded=RegGetValueW(HKEY_CURRENT_USER,key,thresholdsKey,RRF_RT_REG_BINARY,nullptr,values,&size)
                    ==ERROR_SUCCESS && (size==Other || size==sizeof values);
        for (int i=0;i<Other;++i) {
            thresholds.percent[i]=loaded && values[i]>=1 && values[i]<=100 ? values[i] : fallback;
            thresholds.notify[i]=!loaded || size==Other || values[Other+i]!=0;
        }
        count=0;
    }

    bool setEnabled(bool on,const wchar_t *key=path) {
        DWORD value=on;
        if (!save(key,enabledKey,REG_DWORD,&value,sizeof value)) return false;
        enabled=on;
        if (!enabled) count=0;
        return true;
    }

    bool setThresholds(const Thresholds &next,const wchar_t *key=path) {
        if (!next.valid()) return false;
        // Store mouse, keyboard and audio in one write so a failure cannot split the update.
        BYTE values[2*Other];
        for (int i=0;i<Other;++i) {
            values[i]=BYTE(next.percent[i]);
            values[Other+i]=next.notify[i];
        }
        if (!save(key,thresholdsKey,REG_BINARY,values,sizeof values)) return false;
        // Re-enabling a category should not repeat alerts for unrelated devices.
        for (int i=count-1;i>=0;--i)
            if (!next.notify[warned[i].kind]) warned[i]=warned[--count];
        thresholds=next;
        return true;
    }

    void check(const Snapshot &scan,bool (*send)(const wchar_t *)) {
        if (!enabled) return;
        Warning fresh[ARRAYSIZE(scan.items)];
        int n=0;
        wchar_t body[256]{};
        for (int i=0;i<scan.count;++i) {
            auto &d=scan.items[i];
            if (d.receiver || d.unsupported || d.kind==Other || d.level<0 || d.level>100) continue;
            if (!thresholds.notify[d.kind]) continue;
            auto id=identity(d);
            int j=0;
            while (j<count && warned[j].id!=id) ++j;
            if (d.level>=thresholds.percent[d.kind]) {
                if (j<count) warned[j]=warned[--count];
                continue;
            }
            if (j<count) continue;
            for (j=0;j<n && fresh[j].id!=id;++j) {}
            if (j<n) continue;
            fresh[n++]={id,d.kind};
            if (n<=3) {
                wchar_t row[72];
                StringCchPrintfW(row,ARRAYSIZE(row),L"%ls%.40ls  剩余%ls%d%%",n==1?L"":L"\n",
                                 d.name[0]?d.name:L"无线设备",d.estimated?L"约":L"",d.level);
                StringCchCatW(body,ARRAYSIZE(body),row);
            }
        }
        if (!n) return;
        if (n>3) {
            wchar_t extra[32];
            StringCchPrintfW(extra,ARRAYSIZE(extra),L"\n另有 %d 台设备电量低",n-3);
            StringCchCatW(body,ARRAYSIZE(body),extra);
        }
        // Only silence a device once the shell accepts the notification.
        if (!send(body)) return;
        for (int i=0;i<n;++i) {
            if (count==ARRAYSIZE(warned)) {
                --count;
                memmove(warned,warned+1,count*sizeof(*warned));
            }
            warned[count++]=fresh[i];
        }
    }

private:
    // Keep alerts across missing readings and receiver sleep, with bounded storage.
    struct Warning { uint64_t id; Kind kind; };
    Warning warned[64]{};
    int count=0;

    static bool save(const wchar_t *key,const wchar_t *name,DWORD type,const void *data,DWORD size) {
        HKEY h;
        if (RegCreateKeyExW(HKEY_CURRENT_USER,key,0,nullptr,0,KEY_SET_VALUE,nullptr,&h,nullptr)!=ERROR_SUCCESS)
            return false;
        auto result=RegSetValueExW(h,name,0,type,(const BYTE*)data,size);
        RegCloseKey(h);
        return result==ERROR_SUCCESS;
    }

    static uint64_t identity(const Device &d) {
        // Shared receivers can expose several slots or separately named earbuds.
        uint64_t hash=14695981039346656037ull;
        auto mix=[&](unsigned v) { hash=(hash^v)*1099511628211ull; };
        for (size_t i=0;i<sizeof d.container;++i) mix(((const BYTE*)&d.container)[i]);
        mix(d.slot);
        mix(d.kind);
        for (auto p=d.name;*p;++p) mix(*p);
        return hash;
    }
};
