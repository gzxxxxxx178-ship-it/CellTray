#include <IOKit/hid/IOHIDLib.h>
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <thread>
#include "Bridge.h"
#include "../src/Protocols.h"

using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

// IOHID uses no prefix for unnumbered reports. Validate the exact ID and
// payload size from the device descriptor before issuing any vendor command.
struct Layout {
    struct State { unsigned size=0, count=0, id=0; };
    unsigned bits[3][256]{};
    bool numbered=false;
    bool parse(const BYTE *b, size_t n) {
        State state, stack[16];
        int depth=0;
        for (size_t i=0; i<n;) {
            BYTE tag=b[i++];
            if (tag==0xfe) return false;
            unsigned len=tag&3, v=0;
            if (len==3) len=4;
            if (i+len>n) return false;
            for (unsigned j=0; j<len; ++j) v|=unsigned(b[i++])<<(8*j);
            switch (tag&0xfc) {
                case 0x74: state.size=v; break;
                case 0x94: state.count=v; break;
                case 0x84:
                    if (!v || v>255) return false;
                    state.id=v; numbered=true; break;
                case 0xa4: if (depth==16) return false; stack[depth++]=state; break;
                case 0xb4: if (!depth) return false; state=stack[--depth]; break;
                case 0x80: case 0x90: case 0xb0: {
                    auto &total=bits[(tag&0xfc)==0x80?0:(tag&0xfc)==0x90?1:2][state.id];
                    if (state.size>65536 || state.count>65536 ||
                        uint64_t(state.size)*state.count+total>65536) return false;
                    total+=state.size*state.count;
                }
            }
        }
        return depth==0;
    }
    unsigned length(int type,int id) const {
        unsigned b=bits[type][id];
        return b ? (b+7)/8+1 : 0;
    }
    USHORT maximum(int type) const {
        unsigned m=0;
        for(int i=0;i<256;i++) m=std::max(m,length(type,i));
        return USHORT(m);
    }
    bool accepts(int type,int id,unsigned n) const {
        return n>1 && numbered==(id!=0) && length(type,id)==n;
    }
};

struct Port {
    IOHIDDeviceRef dev;
    Layout layout;
    BYTE input[8192]{}, frames[16][271]{};
    int lengths[16]{}, head=0, tail=0;
    bool opened=false, listening=false;
    static CFStringRef mode() { return kCFRunLoopDefaultMode; }
    explicit Port(uint32_t service):dev(IOHIDDeviceCreate(nullptr,service)) {}
    ~Port() {
        if (listening) IOHIDDeviceUnscheduleFromRunLoop(dev,CFRunLoopGetCurrent(),mode());
        if (opened) IOHIDDeviceClose(dev,0);
        if (dev) CFRelease(dev);
    }
    int open() {
        if (opened) return 1;
        auto status=IOHIDDeviceOpen(dev,0);
        if (status) return status==kIOReturnNotPermitted ? -2 : -1;
        opened=true; return 1;
    }
    static void receive(void *ctx, IOReturn err, void *, IOHIDReportType type,
                        uint32_t id, BYTE *data, CFIndex size) {
        auto &p=*static_cast<Port*>(ctx);
        if (err || type!=kIOHIDReportTypeInput || size<=0 || size>271 || id>255 ||
            p.tail-p.head>=16 || (id && data[0]!=id)) return;
        int i=p.tail++%16;
        memcpy(p.frames[i],data,size); p.lengths[i]=int(size);
    }
    void listen() {
        IOHIDDeviceRegisterInputReportCallback(dev,input,sizeof input,receive,this);
        IOHIDDeviceScheduleWithRunLoop(dev,CFRunLoopGetCurrent(),mode());
        listening=true;
    }
    bool send(const BYTE *data,unsigned n,bool feature=false) {
        if (!layout.accepts(feature?2:1,data[0],n)) return false;
        int skip=data[0]?0:1;
        return !IOHIDDeviceSetReport(dev,feature?kIOHIDReportTypeFeature:kIOHIDReportTypeOutput,
                                     data[0],data+skip,n-skip);
    }
    int read(BYTE *data,int capacity,Clock::time_point end) {
        while (Clock::now()<end) {
            if (head!=tail) {
                int i=head++%16;
                if (lengths[i]>capacity) continue;
                memcpy(data,frames[i],lengths[i]); return lengths[i];
            }
            if (CFRunLoopRunInMode(mode(),0.01,true)==kCFRunLoopRunFinished) break;
        }
        return 0;
    }
    bool query(const Product &p, Query q, Readings &out) {
        if (q.mode==Mode::Feature) {
            if (!send(q.data,q.length,true)) return false;
            int skip=q.data[0]?0:1;
            for (int i=0;i<6;i++) {
                std::this_thread::sleep_for(p.protocol==Protocol::Dareu?60ms:
                    p.protocol==Protocol::Razer?8ms:p.protocol==Protocol::Pulsar?50ms:25ms);
                BYTE r[128]{};
                CFIndex n=q.length-skip;
                if (IOHIDDeviceGetReport(dev,kIOHIDReportTypeFeature,q.data[0],r+skip,&n)) break;
                if (n+skip==q.length && decode(p,q,r,q.length,out)) return true;
            }
            return false;
        }
        listen();
        bool aula=p.protocol==Protocol::Aula;
        for(int attempt=0;attempt<(aula?2:1);attempt++) {
            if(attempt) { q.data[2]=0; --q.data[19]; }
            if(q.mode==Mode::Output && !send(q.data,q.length)) continue;
            auto end=Clock::now()+(q.mode==Mode::Listen?3800ms:
                p.protocol==Protocol::Inzone?1000ms:aula?650ms:400ms);
            for(int frame=0;frame<64;frame++) {
                BYTE r[128];
                int n=read(r,128,end);
                if(!n) break;
                if(decode(p,q,r,n,out)) return true;
            }
        }
        return false;
    }
};

// Logitech HID++ and F2, following src/Hid.cpp.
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

static uint64_t uptime() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count();
}

struct Receiver {
    Port &port;
    BYTE slot=1;
    int sequence=0;
    bool transfer(bool write, BYTE *data, DWORD timeout, DWORD length=20) {
        if (write) return port.send(data,length);
        auto end=Clock::now()+std::chrono::milliseconds(timeout);
        while(int n=port.read(data,length,end)) if (unsigned(n)==length) return true;
        return false;
    }
    bool headset(Device &d) {
        BYTE q[271]={0xf2,1,5,0x1e,0xfa,0x82,0x40,0xce,0,0,0,0x20};
        q[17]=0x0b; q[18]=1; q[19]=4;
        for (int step=0;step<2;++step) {
            if (!transfer(true,q,250,sizeof q)) return false;
            auto end=uptime()+800;
            for (;;) {
                BYTE r[271];
                auto now=uptime();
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
        auto until = uptime() + 400;
        for (;;) {
            auto now = uptime();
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
        auto str=CFStringCreateWithCString(nullptr,name,kCFStringEncodingUTF8);
        if (!str) return false;
        CFIndex used=0;
        CFStringGetBytes(str,CFRangeMake(0,CFStringGetLength(str)),kCFStringEncodingUTF32LE,0,false,
                         reinterpret_cast<BYTE*>(d.name),sizeof(d.name)-4,&used);
        CFRelease(str);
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




int scaleHid(ULONG value, LONG lo, LONG hi) {
    if (lo<0 || hi<=lo || value<ULONG(lo) || value>ULONG(hi)) return -1;
    return int(((value-lo)*100ull+(hi-lo)/2)/(hi-lo));
}

static void convert(const Device &d, CTReading &row) {
    row={};
    row.level=d.level; row.kind=d.kind; row.slot=d.slot;
    row.charging=d.charging; row.estimated=d.estimated; row.cable=d.cable;
    auto str=CFStringCreateWithBytes(nullptr,reinterpret_cast<const BYTE*>(d.name),
        wcslen(d.name)*4,kCFStringEncodingUTF32LE,false);
    if (str) {
        CFStringGetCString(str,row.name,sizeof row.name,kCFStringEncodingUTF8);
        CFRelease(str);
    }
}
bool ctProfile(int vid,int pid,CTReading *row) {
    auto p=findProduct(vid,pid);
    if (!p) return false;
    Device d;
    d.kind=p->kind; d.cable=p->cable;
    StringCchCopyW(d.name,128,p->name);
    convert(d,*row); return true;
}

static int standard(Port &port, CTReading *row) {
    CFArrayRef list=IOHIDDeviceCopyMatchingElements(port.dev,nullptr,0);
    if(!list) return 0;
    int status=0;
    for(CFIndex i=0;i<CFArrayGetCount(list);++i) {
        auto e=(IOHIDElementRef)CFArrayGetValueAtIndex(list,i);
        auto page=IOHIDElementGetUsagePage(e), usage=IOHIDElementGetUsage(e);
        auto type=IOHIDElementGetType(e);
        if (!((page==6 && usage==0x20) || (page==0x85 && usage==0x64)) ||
            !(type==kIOHIDElementTypeFeature || type==kIOHIDElementTypeInput_Misc ||
              type==kIOHIDElementTypeInput_Axis) || IOHIDElementIsRelative(e) ||
            IOHIDElementGetReportSize(e)>32 || IOHIDElementGetReportCount(e)!=1) continue;
        status=port.open();
        if (status<0) break;
        status=0;
        IOHIDValueRef value=nullptr;
        if (IOHIDDeviceGetValue(port.dev,e,&value) || !value || !IOHIDValueGetTimeStamp(value)) continue;
        int level=scaleHid(IOHIDValueGetIntegerValue(value),IOHIDElementGetLogicalMin(e),IOHIDElementGetLogicalMax(e));
        if(level>=0) { row->level=level; row->kind=Other; status=1; break; }
    }
    CFRelease(list); return status;
}

int ctRead(uint32_t service,int vid,int pid,int page,int usage,int iface,CTReading *rows) {
    Port port(service);
    if(!port.dev) return 0;
    auto descriptor=(CFDataRef)IOHIDDeviceGetProperty(port.dev,CFSTR("ReportDescriptor"));
    if (!descriptor || CFGetTypeID(descriptor)!=CFDataGetTypeID() ||
        !port.layout.parse(CFDataGetBytePtr(descriptor),CFDataGetLength(descriptor))) return standard(port,rows);
    auto &l=port.layout;
    Channel c{USHORT(page),USHORT(usage),l.maximum(0),l.maximum(1),l.maximum(2),iface};
    auto p=findProduct(vid,pid);
    Query q;
    bool match=p && prepare(*p,c,q,WORD(uptime())) &&
        (q.mode==Mode::Listen || l.accepts(q.mode==Mode::Feature?2:1,q.data[0],q.length));
    bool f2=((vid==0x046d && pid==0x0ad8) || (vid==0x9886 && pid==0x0062)) &&
        page==0xff03 && usage==1 && l.accepts(0,0xf2,271) && l.accepts(1,0xf2,271);
    bool hidpp=vid==0x046d && l.accepts(0,0x11,20) && l.accepts(1,0x11,20) &&
        ((page==0xff00 && usage==2) || (page==0xff43 && (usage==0x202 || usage==0x302)));
    if (!match && !f2 && !hidpp) return standard(port,rows);
    int status=port.open();
    if(status<0) return status;
    if(f2 || hidpp) {
        port.listen();
        Receiver rx{port};
        Device d;
        if(f2) {
            if(!rx.headset(d)) return -1;
            StringCchCopyW(d.name,128,pid==0x0ad8?L"Logitech G735":L"ASTRO A30");
            convert(d,*rows); return 1;
        }
        if((pid&0xff00)!=0xc500) {
            rx.slot=255;
            if(rx.query(d) && d.level>=0) { convert(d,*rows); return 1; }
        }
        int count=0, slots=(pid==0xc52b || pid==0xc532 || pid==0xc548)?6:2;
        for(rx.slot=1;rx.slot<=slots;rx.slot++) {
            Device item;
            if(rx.query(item) && item.level>=0) {
                item.slot=rx.slot; convert(item,rows[count++]);
            }
        }
        return count ? count : -1;
    }
    Readings result;
    if(!port.query(*p,q,result)) return -1;
    for (int i=0;i<result.count;i++) convert(result.items[i],rows[i]);
    return result.count;
}

#define CHECK(expr) do { if(!(expr)) { fprintf(stderr,"Failed: %s\n",#expr); return 1; } } while(0)
#include "../tests/Protocols.h"
int ctTests() {
    Layout raw, numbered, bad;
    BYTE a[]={0x75,8,0x95,64,0xb1,1}, b[]={0x85,17,0x75,8,0x95,19,0x91,2};
    CHECK(raw.parse(a,sizeof a) && raw.accepts(2,0,65) && !raw.accepts(1,0,65));
    CHECK(numbered.parse(b,sizeof b) && numbered.accepts(1,17,20));
    CHECK(!numbered.accepts(1,0,20) && !numbered.accepts(1,17,19));
    CHECK(!bad.parse(b,sizeof b-1));
    CTReading row{};
    CHECK(ctProfile(0x260d,0x37,&row) && !strcmp(row.name,"达尔优无线键盘"));
    return protocolTests();
}
