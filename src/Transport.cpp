#include "Protocols.h"
#include <winioctl.h>
#include <hidclass.h>

// One operation per handle. Drain cancellation before the stack buffer goes away.
static bool finish(HANDLE file, OVERLAPPED &io, BOOL ok, DWORD timeout, DWORD &bytes) {
    if (!ok && GetLastError() != ERROR_IO_PENDING) return false;
    if (GetOverlappedResultEx(file,&io,&bytes,timeout,FALSE)) return true;
    CancelIoEx(file,&io);
    GetOverlappedResult(file,&io,&bytes,TRUE);
    return false;
}

static bool control(HANDLE file, DWORD code, BYTE *buf, DWORD length, DWORD timeout = 200) {
    OVERLAPPED io{};
    bool send = code == IOCTL_HID_SET_FEATURE || code == IOCTL_HID_SET_OUTPUT_REPORT;
    BOOL ok = DeviceIoControl(file,code,send ? buf : nullptr,send ? length : 0,
                              send ? nullptr : buf,send ? 0 : length,nullptr,&io);
    DWORD actual = 0;
    if (!finish(file,io,ok,timeout,actual)) return false;
    // The class driver can exclude the synthetic zero ID from the byte count.
    return send || completeReport(buf[0],actual,length);
}

bool getStandard(HANDLE file, bool feature, BYTE *buf, DWORD length) {
    return control(file,feature ? IOCTL_HID_GET_FEATURE : IOCTL_HID_GET_INPUT_REPORT,buf,length);
}

static bool featureQuery(HANDLE h, const Product &p, const Query &q, Readings &out) {
    BYTE buf[128]{};
    memcpy(buf,q.data,q.length);
    if (!control(h,IOCTL_HID_SET_FEATURE,buf,q.length)) return false;
    int delay = p.protocol == Protocol::Razer ? 8 : p.protocol == Protocol::Dareu ? 60 :
                p.protocol == Protocol::Pulsar ? 50 : 25;
    for (int i=0;i<6;++i) {
        Sleep(delay);
        memset(buf,0,q.length);
        buf[0]=q.data[0];
        if (!control(h,IOCTL_HID_GET_FEATURE,buf,q.length)) break;
        if (decode(p,q,buf,q.length,out)) return true;
    }
    return false;
}

bool readProduct(const wchar_t *path, const Product &p, const Query &q, Channel c, Readings &out) {
    DWORD access = q.mode == Mode::Listen ? GENERIC_READ : GENERIC_READ | GENERIC_WRITE;
    Handle h(CreateFileW(path,access,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,FILE_FLAG_OVERLAPPED,nullptr));
    // Keyboard/mouse system collections can permit feature controls while disallowing input access.
    if (!h.valid() && q.mode == Mode::Feature)
        h.h=CreateFileW(path,0,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,FILE_FLAG_OVERLAPPED,nullptr);
    if (!h.valid()) return false;
    if (q.mode == Mode::Feature) return featureQuery(h.h,p,q,out);

    // Rapoo sends unsolicited battery frames. Do not send unlock, pairing or configuration commands.
    bool aula = p.protocol == Protocol::Aula;
    int attempts = aula ? 2 : 1;
    for (int i=0;i<attempts;++i) {
        if (q.mode == Mode::Output) {
            if (i == 0) {
                OVERLAPPED io{};
                DWORD sent = 0;
                BOOL ok=WriteFile(h.h,q.data,q.length,nullptr,&io);
                if (!finish(h.h,io,ok,250,sent) || sent!=q.length) continue;
            } else {
                BYTE request[20];
                memcpy(request,q.data,sizeof request);
                request[2]=0; --request[19];
                if (!control(h.h,IOCTL_HID_SET_OUTPUT_REPORT,request,sizeof request)) continue;
            }
        }
        const auto end = GetTickCount64() + (q.mode == Mode::Listen ? 3800 :
                        p.protocol == Protocol::Inzone ? 1000 : aula ? 650 : 400);
        for (int frames=0;frames<64;++frames) {
            auto now=GetTickCount64();
            if (now >= end) break;
            BYTE buf[128];
            OVERLAPPED io{};
            DWORD n=0;
            BOOL ok=ReadFile(h.h,buf,c.input,nullptr,&io);
            if (!finish(h.h,io,ok,DWORD(end-now),n) || !n) break;
            // Windows includes a dummy zero-byte ID on unnumbered reports.
            unsigned offset = buf[0] == 0 ? 1 : 0;
            if (decode(p,q,buf+offset,n-offset,out)) return true;
        }
    }
    return false;
}
