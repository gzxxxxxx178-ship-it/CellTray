#include "Protocols.h"
#include <cfgmgr32.h>
#include <devpkey.h>
#include <hidsdi.h>

bool decodeUnified(Device &d, const BYTE *caps, const BYTE *r) {
    if (!caps || !r) return false;
    if (caps[5] & 2) {
        if (r[4] > 100) return false;
        d.level = r[4];
    } else {
        switch (r[5]) {
            case 1: d.note = L"极低"; break;
            case 2: d.note = L"较低"; break;
            case 4: d.note = L"良好"; break;
            case 8: d.note = L"充足"; break;
            default: return false;
        }
    }
    d.charging = r[6] == 1 || r[6] == 2;
    return true;
}

int estimateLogitech(int mv) {
    // Single-cell approximation for HID++ 1001. Never label this as a device percentage.
    static const int curve[]={3500,3690,3730,3760,3790,3830,3870,3920,3980,4060,4190};
    if (mv<3100 || mv>4350) return -1;
    if (mv<=curve[0]) return 0;
    for (int i=1;i<=10;++i) {
        if (mv<=curve[i]) return (i-1)*10+(mv-curve[i-1])*10/(curve[i]-curve[i-1]);
    }
    return 100;
}

struct Receiver {
    HANDLE file;
    BYTE slot = 1;
    int sequence = 0;

    bool transfer(bool write, BYTE *data, DWORD timeout, DWORD length=20) {
        OVERLAPPED ov{};
        DWORD bytes = 0;
        // The receiver handle belongs to this worker, with one request in flight at a time.
        BOOL ok = write ? WriteFile(file, data, length, nullptr, &ov) : ReadFile(file, data, length, nullptr, &ov);
        if (!ok && GetLastError() != ERROR_IO_PENDING) return false;
        if (GetOverlappedResultEx(file, &ov, &bytes, timeout, FALSE)) return bytes == length;
        CancelIoEx(file, &ov);
        GetOverlappedResult(file, &ov, &bytes, TRUE);
        return false;
    }

    bool headset(Device &d) {
        BYTE q[271]={0xf2,1,5,0x1e,0xfa,0x82,0x40,0xce,0,0,0,0x20};
        q[17]=0x0b; q[18]=1; q[19]=4;
        for (int step=0;step<2;++step) {
            if (!transfer(true,q,250,sizeof q)) return false;
            auto end=GetTickCount64()+800;
            for (;;) {
                BYTE r[271];
                auto now=GetTickCount64();
                if (now>=end || !transfer(false,r,DWORD(end-now),sizeof r)) return false;
                if (r[0]!=0xf2 || r[1] || r[16]!=q[16] || r[17]!=q[17]) continue;
                if (!r[18] || r[18]==255) return false;
                if (step==1) {
                    if (r[18]>100) return false;
                    d.kind=Audio; d.level=r[18]; d.charging=r[20]==1 || r[20]==2;
                    return true;
                }
                q[16]=r[18]; q[18]=0; q[19]=0;
                break;
            }
        }
        return false;
    }

    bool ask(BYTE *r, BYTE feature, int function, BYTE a = 0, BYTE b = 0) {
        BYTE cmd = BYTE((function << 4) | (1 + (++sequence % 15)));
        BYTE q[20] = {0x11, slot, feature, cmd, a, b};
        if (!transfer(true, q, 300)) return false;
        auto until = GetTickCount64() + 400;
        for (;;) {
            auto now = GetTickCount64();
            if (now >= until || !transfer(false, r, DWORD(until - now))) return false;
            if (r[0] != 0x11 || r[1] != slot) continue;
            if (r[2] == 0xff && r[3] == feature && r[4] == cmd) return false;
            if (r[2] == feature && r[3] == cmd) return true;
        }
    }

    BYTE feature(WORD id) {
        BYTE r[20];
        return ask(r, 0, 0, BYTE(id >> 8), BYTE(id)) ? r[4] : 0;
    }

    bool query(Device &d) {
        BYTE idx = feature(5), r[20], caps[20];
        if (!idx || !ask(r, idx, 0) || !r[4] || r[4] > 96) return false;
        const int length = r[4];
        char name[97]{};
        for (int pos = 0; pos < length; pos += 16) {
            if (!ask(r, idx, 1, BYTE(pos))) return false;
            memcpy(name + pos, r + 4, length - pos < 16 ? length - pos : 16);
        }
        if (!MultiByteToWideChar(CP_UTF8, 0, name, -1, d.name, ARRAYSIZE(d.name))) return false;
        if (ask(r, idx, 2)) {
            switch (r[4]) {
                case 0: case 1: d.kind = Keyboard; break;
                case 3: case 4: case 5: d.kind = Mouse; break;
                case 8: case 9: d.kind = Audio; break;
            }
        }
        idx = feature(0x1004);
        if (idx && ask(caps, idx, 0) && ask(r, idx, 1) && decodeUnified(d, caps, r)) return true;
        idx = feature(0x1000);
        if (idx && ask(r, idx, 0) && r[4] <= 100) {
            d.charging = r[6] == 1 || r[6] == 2 || r[6] == 4;
            if (r[6]==3) d.level=100;
            else if (r[4] || !d.charging) d.level=r[4];
            return true;
        }
        idx=feature(0x1001);
        if (idx && ask(r,idx,0)) {
            d.charging=(r[6]&0x80) && (r[6]&7)<2;
            d.level=estimateLogitech(r[4]*256+r[5]);
            d.estimated=d.level>=0;
        }
        return true;
    }
};




static constexpr DWORD shared = FILE_SHARE_READ|FILE_SHARE_WRITE;
bool getStandard(HANDLE file, bool feature, BYTE *buf, DWORD length);

int scaleHid(ULONG value, LONG lo, LONG hi) {
    if (lo<0 || hi<=lo || value<ULONG(lo) || value>ULONG(hi)) return -1;
    return int(((value-lo)*100ull+(hi-lo)/2)/(hi-lo));
}

// Never poll arbitrary input reports. Only ask for reports whose HID descriptor
// explicitly declares Battery Strength or Relative State of Charge.
static int standard(const wchar_t *path, PHIDP_PREPARSED_DATA data, const HIDP_CAPS &caps, bool feature) {
    auto type=feature ? HidP_Feature : HidP_Input;
    USHORT count=feature ? caps.NumberFeatureValueCaps : caps.NumberInputValueCaps;
    USHORT length=feature ? caps.FeatureReportByteLength : caps.InputReportByteLength;
    if (!count || count>128 || length<2 || length>1024) return -1;
    HIDP_VALUE_CAPS values[128];
    if (HidP_GetValueCaps(type,values,&count,data)!=HIDP_STATUS_SUCCESS) return -1;
    for (int i=0;i<count;++i) {
        const auto &v=values[i];
        USAGE usage=v.UsagePage==6 ? 0x20 : v.UsagePage==0x85 ? 0x64 : 0;
        if (!usage || !v.IsAbsolute || v.BitSize>32 || v.LogicalMin<0 || v.LogicalMax<=v.LogicalMin) continue;
        if (v.IsRange ? (usage<v.Range.UsageMin || usage>v.Range.UsageMax)
                      : (v.NotRange.Usage!=usage || v.ReportCount!=1)) continue;
        Handle file(CreateFileW(path,feature?0:GENERIC_READ,shared,nullptr,OPEN_EXISTING,FILE_FLAG_OVERLAPPED,nullptr));
        if (!file.valid()) return -1;
        BYTE buf[1024]{};
        buf[0]=v.ReportID;
        ULONG raw=0;
        if (!getStandard(file.h,feature,buf,length) || buf[0]!=v.ReportID) continue;
        if (HidP_GetUsageValue(type,v.UsagePage,v.LinkCollection,usage,&raw,data,(PCHAR)buf,length)==HIDP_STATUS_SUCCESS)
            return scaleHid(raw,v.LogicalMin,v.LogicalMax);
    }
    return -1;
}

struct Physical {
    GUID group{};
    Device info;
    const Product *profile=nullptr;
    bool found=false, attempted=false, receiver=false, logi=false;
    unsigned attempts=0;
};
struct Scan {
    Physical devices[64];
    int count=0;
    Physical *get(GUID id, WORD vid, WORD pid) {
        for (int i=0;i<count;++i) {
            auto &v=devices[i];
            if (v.info.vid==vid && v.info.pid==pid && IsEqualGUID(v.group,id)) return &v;
        }
        if (count==ARRAYSIZE(devices)) return nullptr;
        auto &v=devices[count++];
        v.group=v.info.container=id; v.info.vid=vid; v.info.pid=pid;
        v.profile=findProduct(vid,pid);
        return &v;
    }
};

static bool has(const wchar_t *s, const wchar_t *part) {
    return FindStringOrdinal(FIND_FROMSTART,s,-1,part,-1,TRUE)>=0;
}

static GUID containerOf(const wchar_t *path) {
    DEVPROPTYPE type=0;
    wchar_t instance[MAX_DEVICE_ID_LEN]{};
    ULONG len=sizeof instance;
    DEVINST node=0;
    GUID key{};
    if (CM_Get_Device_Interface_PropertyW(path,&DEVPKEY_Device_InstanceId,&type,(PBYTE)instance,&len,0)==CR_SUCCESS &&
        type==DEVPROP_TYPE_STRING && CM_Locate_DevNodeW(&node,instance,0)==CR_SUCCESS) {
        len=sizeof key;
        if (CM_Get_DevNode_PropertyW(node,&DEVPKEY_Device_ContainerId,&type,(PBYTE)&key,&len,0)==CR_SUCCESS &&
            type==DEVPROP_TYPE_GUID) return key;
    }
    return GUID{};
}

static bool descriptive(const wchar_t *name) {
    // These receivers include the keyboard model before the 2.4G suffix.
    if (has(name,L"MCHOSE G87 V3") || has(name,L"MCHOSE K87 V3")) return true;
    return name[0] && !has(name,L"receiver") && !has(name,L"dongle") && !has(name,L"接收器") &&
           !has(name,L"2.4g") && !has(name,L"2.4 g") && !has(name,L"USB Input");
}

static void identify(Physical &g, HANDLE h, const HIDP_CAPS &c) {
    auto &d=g.info;
    if (!d.name[0]) {
        wchar_t s[128]{};
        if (HidD_GetProductString(h,s,sizeof s)) {
            s[127]=0;
            StringCchCopyW(d.name,ARRAYSIZE(d.name),s);
            g.receiver=has(s,L"receiver") || has(s,L"dongle") || has(s,L"2.4g") ||
                has(s,L"2.4 g") || has(s,L"无线") || has(s,L"wireless") || has(s,L"接收器");
        }
    }
    if (has(d.name,L"headset") || has(d.name,L"headphone") || has(d.name,L"耳机") || has(d.name,L"buds")
        || (c.UsagePage==11 && c.Usage==5)) d.kind=Audio;
    else if (has(d.name,L"mouse") || has(d.name,L"鼠标")) d.kind=Mouse;
    else if (has(d.name,L"keyboard") || has(d.name,L"键盘")) d.kind=Keyboard;
    else if (d.kind==Other && c.UsagePage==1 && (c.Usage==2 || c.Usage==6)) d.kind=c.Usage==2?Mouse:Keyboard;
}

static void logitech(const wchar_t *path, Physical &g, Snapshot &out, bool f2) {
    g.logi=g.attempted=true;
    Handle io(CreateFileW(path,GENERIC_READ|GENERIC_WRITE,shared,nullptr,OPEN_EXISTING,FILE_FLAG_OVERLAPPED,nullptr));
    if (!io.valid()) return;
    Receiver reader{io.h};
    WORD pid=g.info.pid;
    if (f2) {
        Device d;
        if (reader.headset(d)) {
            d.container=g.group;
            StringCchCopyW(d.name,128,pid==0x0ad8 ? L"Logitech G735" : L"ASTRO A30");
            out.add(d);
            g.found=true;
        }
        return;
    }
    if ((pid&0xff00)!=0xc500) {
        reader.slot=0xff;
        Device d;
        if (reader.query(d)) {
            d.vid=g.info.vid; d.pid=pid; d.cable=(pid&0xff00)!=0x0a00;
            d.container=g.group;
            out.add(d); g.found=true;
            return;
        }
    }
    int slots=(pid==0xc52b || pid==0xc532 || pid==0xc548) ? 6 : 2;
    for (;reader.slot<=slots;++reader.slot) {
        Device d;
        if (reader.query(d)) {
            d.vid=g.info.vid; d.pid=pid;
            d.container=g.group; d.slot=reader.slot;
            out.add(d);
            g.found=true;
        }
    }
}

static void inspect(wchar_t *path, Scan &scan, Snapshot &out) {
    CharLowerBuffW(path,DWORD(wcslen(path)));
    if (wcsstr(path,L"\\\\?\\hid#vid_")!=path || !wcsstr(path,L"&pid_")) return;
    Handle file(CreateFileW(path,0,shared,nullptr,OPEN_EXISTING,0,nullptr));
    HIDD_ATTRIBUTES a{};
    a.Size=sizeof a;
    PHIDP_PREPARSED_DATA data=nullptr;
    if (!file.valid() || !HidD_GetAttributes(file.h,&a) ||
        a.VendorID!=wcstoul(wcsstr(path,L"vid_")+4,nullptr,16) ||
        a.ProductID!=wcstoul(wcsstr(path,L"pid_")+4,nullptr,16)) return;
    auto g=scan.get(containerOf(path),a.VendorID,a.ProductID);
    if (!g || g->found || !HidD_GetPreparsedData(file.h,&data)) return;
    HIDP_CAPS c{};
    if (HidP_GetCaps(data,&c)!=HIDP_STATUS_SUCCESS) { HidD_FreePreparsedData(data); return; }
    identify(*g,file.h,c);
    auto profile=g->profile;
    // Do not GET_FEATURE on Rapoo receivers. Their battery is a passive input stream.
    if ((!profile || profile->protocol!=Protocol::Rapoo) && g->info.level<0) {
        int level=standard(path,data,c,true);
        if (level<0) level=standard(path,data,c,false);
        if (level>=0) { g->info.level=level; g->info.standard=true; }
    }
    auto iface=wcsstr(path,L"&mi_");
    Channel channel{c.UsagePage,c.Usage,c.InputReportByteLength,c.OutputReportByteLength,
                    c.FeatureReportByteLength,iface ? int(wcstoul(iface+4,nullptr,16)) : -1};
    Query q;
    bool matched=profile && prepare(*profile,channel,q,WORD(GetTickCount64()));
    // Some receivers expose only opaque constant fields (zero data indices).
    // In that case the product, collection and exact byte counts are the available evidence.
    if (matched && q.mode!=Mode::Listen &&
        (q.mode==Mode::Feature ? c.NumberFeatureDataIndices : c.NumberOutputDataIndices)) {
        // Identical VID/PIDs sometimes ship with different report layouts.
        // Verify the requested report ID against the actual descriptor before sending.
        char scratch[128]{};
        auto type=q.mode==Mode::Feature ? HidP_Feature : HidP_Output;
        matched=HidP_InitializeReportForID(type,q.data[0],data,scratch,q.length)==HIDP_STATUS_SUCCESS;
    }
    HidD_FreePreparsedData(data);
    bool f2=((a.VendorID==0x046d && a.ProductID==0x0ad8) || (a.VendorID==0x9886 && a.ProductID==0x0062))
        && c.UsagePage==0xff03 && c.Usage==1 && channel.input==271 && channel.output==271;
    bool hidpp=a.VendorID==0x046d && channel.input==20 && channel.output==20 &&
        ((c.UsagePage==0xff00 && c.Usage==2) || (c.UsagePage==0xff43 && (c.Usage==0x202 || c.Usage==0x302)));
    if (f2 || hidpp) {
        logitech(path,*g,out,f2);
        return;
    }
    if (!matched || g->attempts>=3) return;
    g->attempted=true;
    ++g->attempts;
    Readings readings;
    if (!readProduct(path,*profile,q,channel,readings)) return;
    for (int i=0;i<readings.count;++i) {
        auto &d=readings.items[i];
        d.vid=a.VendorID; d.pid=a.ProductID;
        d.container=g->group;
        if (readings.count==1 && descriptive(g->info.name) &&
            profile->protocol!=Protocol::Inzone && profile->protocol!=Protocol::Dareu)
            StringCchCopyW(d.name,ARRAYSIZE(d.name),g->info.name);
        out.add(d);
    }
    g->found=true;
}

static void fallback(Scan &scan, Snapshot &out) {
    for (int i=0;i<scan.count;++i) {
        auto &g=scan.devices[i];
        auto &d=g.info;
        if (g.found || (!g.receiver && !g.profile && !g.logi && !d.standard)) continue;
        if (g.profile) {
            if (!descriptive(d.name)) StringCchCopyW(d.name,ARRAYSIZE(d.name),g.profile->name);
            d.kind=g.profile->kind;
            d.cable=g.profile->cable;
        } else if (g.logi) {
            if (d.pid==0x0ad8 || d.vid==0x9886) {
                d.kind=Audio;
                StringCchCopyW(d.name,128,d.vid==0x9886 ? L"ASTRO A30" : L"Logitech G735");
            } else if (!descriptive(d.name)) StringCchCopyW(d.name,128,L"罗技无线接收器");
        }
        else if (!d.name[0]) StringCchPrintfW(d.name,ARRAYSIZE(d.name),L"HID %04X:%04X",d.vid,d.pid);
        d.receiver=d.level<0;
        d.unsupported=d.receiver && !g.attempted;
        out.add(d);
    }
}

void readHid(Snapshot &out) {
    GUID guid;
    HidD_GetHidGuid(&guid);
    for (int retry=0;retry<3;++retry) {
        ULONG len=0;
        if (CM_Get_Device_Interface_List_SizeW(&len,&guid,nullptr,0)!=CR_SUCCESS) break;
        auto paths=(wchar_t *)calloc(len,sizeof(wchar_t));
        if (!paths) break;
        auto err=CM_Get_Device_Interface_ListW(&guid,nullptr,paths,len,0);
        if (err==CR_SUCCESS) {
            Scan scan;
            for (auto p=paths;*p;p+=wcslen(p)+1) inspect(p,scan,out);
            fallback(scan,out);
        }
        free(paths);
        if (err==CR_SUCCESS) return;
    }
    out.error=true;
}
