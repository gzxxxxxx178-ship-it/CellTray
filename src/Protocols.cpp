#include "Protocols.h"

using P = Protocol;
static const Product products[] = {
#include "Products.inc"
};

const Product *allProducts(size_t &count) {
    count = ARRAYSIZE(products);
    return products;
}

const Product *findProduct(WORD vid, WORD pid) {
    size_t lo = 0, hi = ARRAYSIZE(products);
    while (lo < hi) {
        size_t mid = (lo + hi) / 2;
        const auto &p = products[mid];
        if (p.vid == vid && p.pid == pid) return &p;
        if (p.vid < vid || (p.vid == vid && p.pid < pid)) lo = mid + 1;
        else hi = mid;
    }
    return nullptr;
}

static BYTE sum(const BYTE *b, size_t n) {
    BYTE s = 0;
    for (size_t i = 0; i < n; ++i) s += b[i];
    return s;
}

static BYTE parity(const BYTE *b, size_t n) {
    BYTE x = 0;
    for (size_t i = 0; i < n; ++i) x ^= b[i];
    return x;
}

// All lengths include the Windows report ID byte, even for unnumbered reports.
// Whitelist both product and collection. No output is allowed on unknown hardware.
bool prepare(const Product &p, Channel c, Query &q, WORD transaction) {
    q = Query{};
    auto feature = [&](int length) {
        q.mode = Mode::Feature;
        q.length = length;
        return c.feature == length;
    };
    auto output = [&](int length) {
        q.length = length;
        return c.output == length && c.input >= 3 && c.input <= 128;
    };
    auto page = [&](int up, int usage) { return c.page == up && c.usage == usage; };
    auto put = [&](const char *bytes, size_t n) { memcpy(q.data, bytes, n); };
    auto b = q.data;
    switch (p.protocol) {
        case P::Dareu:
            if (!page(12,1) || !feature(65)) return false;
            if (p.pid == 0x0037 && c.iface != 3) return false;
            if ((p.pid == 0x1131 || p.pid == 0x0211) && c.iface != 1) return false;
            b[0] = p.arg; b[1] = p.cable ? 0 : 0x10;
            b[2] = 3; b[3] = 7; b[4] = 0x80;
            return true;
        case P::Razer:
            if (!feature(91) || !(page(12,1) || c.page == 0xff00 || c.page == 1)) return false;
            b[2] = p.arg; b[6] = 2; b[7] = 7; b[8] = 0x80;
            b[89] = parity(b+3,86);
            return true;
        case P::McMouse:
            if ((c.page != 0xff01 && c.page != 0xff0b) || !feature(21)) return false;
            b[0] = 0x11; b[1] = 0xf9; memset(b+2,0xff,19);
            return true;
        case P::Rong:
            b[1] = 0xf7;
            return c.iface == 2 && page(0xffff,2) && feature(65);
        case P::Pulsar:
            b[2] = 8; b[3] = 0x81; b[4] = 1; b[63] = 0x8a;
            return page(0xffff,1) && (c.iface == 2 || c.iface == 3) && feature(65);
        case P::Compx:
            b[0] = 8; b[1] = 4; b[16] = 0x49;
            return page(0xff02,2) && c.input == 17 && output(17);
        case P::Near:
            b[0] = p.arg; b[1] = 1; b[3] = 0x1a;
            return (c.page == 0xffb1 || c.page == 0xffb2) && output(64);
        case P::Rapoo:
            q.mode = Mode::Listen;
            return (page(0xff00,2) || (p.pid == 0x187b && page(0xff00,14))) && c.input >= 7 && c.input <= 128;
        case P::Aula:
            b[0] = 0x13; b[1] = 0x4a; b[2] = 1; b[19] = sum(b,19);
            return (page(0xff02,2) || page(0xff04,2)) && c.input == 20 && output(20);
        case P::Ajazz:
            b[1] = 0x20; b[2] = 1; b[32] = 0x21;
            return c.iface == 3 && c.page == 0xff60 && output(33);
        case P::Sonix:
            put("\x00\xaa\x10\x18",4);
            return page(0xff80,1) && (output(33) || output(65));
        case P::McKey:
            put("\x00\x55\x05\x00\x38\x38",6);
            return c.page == 1 && c.usage != 2 && c.usage != 6 && output(65) && c.input == 65;
        case P::McQhw:
            if (!page(0xff80,1) || c.iface!=2 || c.input!=64 || !output(64)) return false;
            // QHW battery command 0x0904. The XOR starts after the report ID and version.
            put("\x4d\x01\x03\x00\x04\x09\x00",7);
            b[7]=BYTE(transaction);
            b[8]=parity(b+2,6);
            return true;
        case P::RogKey:
            b[1] = 0x12; b[2] = 1;
            return page(0xff00,1) && output(65);
        case P::RogMouse:
            b[0] = p.arg == 3 ? 3 : 0; b[1] = 0x12; b[2] = 7;
            return c.page == 0xff01 && output(b[0] ? 64 : 65);
        case P::Arctis1: case P::Arctis7:
            b[0] = 6; b[1] = p.protocol == P::Arctis1 ? 0x12 : 0x18;
            return page(0xff43,0x202) && c.output >= 2 && c.output <= 65 && output(c.output);
        case P::Nova5: case P::Plus: case P::Nova7: case P::NovaPro:
            b[0] = p.protocol == P::NovaPro ? 6 : 0; b[1] = 0xb0;
            return page(0xffc0,1) && c.output >= 2 && c.output <= 65 && output(c.output);
        case P::Aerox:
            b[1] = 0xd2;
            return c.iface == 3 && c.page >= 0xff00 && c.output >= 2 && c.output <= 65 && output(c.output);
        case P::Cloud3:
            b[0] = 0x66; b[1] = 0x89;
            return page(0xff13,1) && output(52);
        case P::Cloud3S:
            put("\x0c\x02\x03\x01\x00\x06",6);
            return page(0x1c0,1) && output(52);
        case P::Cloud2:
            put("\x06\xff\xbb\x02",4);
            return page(0xff90,0x303) && (output(52) || output(20));
        case P::Flight2:
            b[0] = 0x50; b[1] = 2;
            return page(0xff90,0xff00) && c.output >= 2 && c.output <= 64 && output(c.output);
        case P::FlightS:
            put("\x06\x00\x02\x00\x9a\x00\x00\x68\x4a\x8e\x0a\x00\x00\x00\xbb\x02",16);
            return page(0xff13,1) && output(62);
        case P::Alpha:
            put("\x21\xbb\x0b",3);
            return c.page >= 0xff00 && output(31);
        case P::CorsairVoid:
            b[0] = 0xc9; b[1] = 0x64;
            return page(0xffc5,1) && c.output >= 2 && c.output <= 65 && output(c.output);
        case P::Slip: case P::Bragi:
            b[0] = p.protocol == P::Bragi ? 2 : 0;
            b[1] = p.arg; b[2] = 2; b[3] = 15;
            return page(0xff42,1) && output(b[0] ? 64 : 65);
        case P::McAudio:
            put("\x55\x65\x01",3);
            return page(0xff90,1) && output(64);
        case P::McAudio2:
            put("\x55\xaa\x01\x00\x01\x00\x01\x0b",8);
            return page(0xff07,0x222) && output(64);
        case P::RzAudio:
            b[0] = 2; b[2] = 0x60; b[6] = 4; b[9] = p.arg; b[10] = 0x21;
            b[62] = parity(b,62);
            return page(0xff14,1) && output(64);
        case P::Inzone:
            put("\x02\x0c\x01\x00\xfc\x08\x96\xc3\x41\x04\x01",11);
            b[11] = BYTE(transaction); b[12] = BYTE((transaction >> 8) | 0x40);
            b[13] = sum(b+6,7);
            return page(0xff04,1) && output(64);
        default: return false;
    }
}

// Input frames below use the protocol's byte offsets, without the dummy
// report ID for unnumbered input. Feature reports retain the Windows ID.
bool decode(const Product &p, const Query &q, const BYTE *r, size_t n, Readings &out) {
    out.count = 0;
    if (!r || !n || n > 128 || (q.mode == Mode::Feature && n != q.length)) return false;
    if (q.mode==Mode::Output && n==q.length && !memcmp(r,q.data,n)) return false;
    auto add = [&](int level, bool charging = false, const wchar_t *label = nullptr) {
        if (level < 0 || level > 100 || out.count >= 3) return false;
        auto &d = out.items[out.count++];
        d = Device{};
        d.level = level; d.charging = charging; d.kind = p.kind; d.cable = p.cable;
        StringCchCopyW(d.name,ARRAYSIZE(d.name),label ? label : p.name);
        return true;
    };
    switch (p.protocol) {
        case P::Dareu: {
            if (n != 65 || r[0] != p.arg || r[1] != (q.data[1] | 2) || r[3] != 7 || r[4] != 0x80) return false;
            int full = r[9] ? r[9] : (r[8] ? 100 : 0);
            return full > 0 && full <= 100 && r[8] <= full && add((r[8]*100+full/2)/full);
        }
        case P::Razer:
            return n == 91 && !r[0] && r[1] == 2 && r[2] == p.arg && !r[3] && !r[4] && !r[5] &&
                r[6] == 2 && r[7] == 7 && r[8] == 0x80 && parity(r+3,86) == r[89] && add((r[10]*100+127)/255);
        case P::McMouse:
            return n == 21 && r[0] == 0x11 && r[1] == 0xf9 && r[11] != 255 && add(255-r[11],r[12] == 254);
        case P::Rong:
            if (n != 65 || r[0] || r[1] > 1 || (r[9]&1) || r[7] > 3) return false;
            if (r[7] != 2 && !r[4] && r[2]) add(r[2]);
            if (r[7] != 1 && !r[5] && r[3] && add(r[3],false,L"无线鼠标")) out.items[out.count-1].kind = Mouse;
            return out.count != 0;
        case P::Pulsar:
            return n == 65 && !r[0] && r[1] == 1 && !memcmp(r+2,q.data+2,3) && r[7] && add(r[7]);
        case P::Compx:
            return n == 17 && r[0] == 8 && r[1] == 4 && sum(r,n) == 0x55 && r[6] && add(r[6],r[7] == 1);
        case P::Near:
            return n >= 10 && r[0] == p.arg && r[1] == 1 && !r[2] && r[8] && add(r[8],r[9] == 1);
        case P::Rapoo:
            if (n>=7 && r[0]==0xbb && r[1]==0xb0) return r[5]==1 && r[6] && add(r[6]);
            if (n>=9 && r[0]==0xbd) return (r[7]==1 || r[7]==2) && r[8] && add(r[8],r[7]==2);
            return n>=9 && r[0]==7 && ((r[1]&0xf0)==0x10 || (r[1]&0xf0)==0x20) && r[8]>=2 && add(r[8],r[7]&2);
        case P::Aula:
            if (n!=20 || r[0]!=0x13 || r[3]) return false;
            if (sum(r,19)!=r[19] && !(p.vid==0x41e4 && r[19]==0 && r[2]==1)) return false;
            if ((r[1]&127)==0x4a && r[4]==2) return r[5] && add(r[5],r[6]==0x10);
            return r[1]==10 && r[4]==4 && r[5]==5 && r[6] && add(r[6],r[7]==0x10);
        case P::Ajazz:
            return n>=4 && r[0]==0x20 && r[1]==1 && !r[2] && r[3] && add(r[3]);
        case P::Sonix:
            return n>=27 && r[0]==0x55 && r[1]==0x10 && !r[3] && !r[4] && r[25] && add(r[25],r[26]==1);
        case P::McKey:
            return n>=41 && r[0]==0xaa && r[1]==5 && !r[5] && !r[6] && (r[40]&127) && add(r[40]&127,r[40]&128);
        case P::McQhw:
            return n>=11 && !memcmp(r,q.data,3) && r[3]==2 && !memcmp(r+4,q.data+4,4) &&
                parity(r+2,8)==r[10] && r[8]<=2 && r[9] && add(r[9],r[8]==1);
        case P::RogKey:
            return n>=9 && n>p.arg && r[0]==0x12 && r[1]==1 && r[p.arg] && add(r[p.arg],r[8]==1);
        case P::RogMouse:
            if (p.arg == 3) { if (r[0]!=3) return false; ++r; --n; }
            return n>=10 && r[0]==0x12 && r[1]==7 && (r[4] || r[9]) && add(r[4]*(p.arg==1 ? 25 : 1),r[9]!=0);
        case P::Arctis1: return n>=4 && r[0]==6 && r[1]==0x12 && r[2]!=1 && add(r[3]);
        case P::Arctis7: return n>=3 && r[0]==6 && r[1]==0x18 && r[2] && add(r[2]);
        case P::Plus: return n>=4 && r[0]==0xb0 && r[1]!=1 && add(r[2]*25,r[3]==1);
        case P::Nova5: return n>=5 && r[0]==0xb0 && r[1]!=2 && add(r[3],r[4]==1);
        case P::Nova7: return n>=4 && r[0]==0xb0 && r[1]==3 && r[3] && add(r[2]*100/p.arg,r[3]==1 || r[3]==2);
        case P::NovaPro: return n>=16 && r[0]==6 && r[1]==0xb0 && r[15]!=1 && add((r[6]*100+4)/8,r[15]==2);
        case P::Aerox: {
            if (n<2 || r[0]!=0xd2) return false;
            int level=r[1]&127;
            return add(level<=21 ? (level-1)*5 : level,r[1]&128);
        }
        case P::Cloud3: return n>=5 && r[0]==0x66 && r[1]==0x89 && r[4] && add(r[4]);
        case P::Cloud3S: return n>=7 && r[0]==12 && r[5]==6 && r[6] && add(r[6]);
        case P::Cloud2: return n>=8 && !memcmp(r,q.data,4) && r[7] && add(r[7]);
        case P::Flight2: return n>=4 && r[0]==0x51 && r[1]==2 && r[2] && add(r[2],r[3]==1);
        case P::FlightS: return n>=8 && r[0]!=10 && r[2]==0xbb && r[3]==2 && r[7] && add(r[7]);
        case P::Alpha: return n>=4 && !memcmp(r,q.data,3) && r[3] && add(r[3]);
        case P::CorsairVoid: return n>=5 && r[0]==100 && r[4] && add(r[2]&127,r[4]==4 || r[4]==5);
        case P::Bragi: case P::Slip: {
            if (p.protocol==P::Bragi) { if (r[0]!=1) return false; ++r; --n; }
            if (n<5 || r[0]!=p.arg-8 || r[1]!=2 || r[2]) return false;
            int raw=r[3]+256*r[4];
            return raw && raw<=1000 && add((raw+5)/10);
        }
        case P::McAudio: return n>=4 && r[0]==0x55 && r[1]==0x65 && r[3]>=2 && r[3]<=4 && add(r[2],r[3]==3);
        case P::McAudio2:
            return n>=10 && r[0]==0x55 && r[1]==0xaa && !r[5] && r[6]==1 && r[7]==11 && r[8] && add(r[9]&127,r[9]&128);
        case P::RzAudio:
            return n>=14 && r[0]==2 && (r[2]&0xe0)==0x60 && (r[9]==p.arg || r[9]==128) && r[10]==0x21 &&
                (r[11]==1 || r[11]==2) && r[12]==1 && r[13] && add(r[13]);
        case P::Inzone:
            if (n<20 || r[0]!=2 || r[9]!=4 || r[10]!=16 || memcmp(r+11,q.data+11,2) || sum(r+5,14)!=r[19]) return false;
            add(r[14],false,L"INZONE Buds · 左耳");
            add(r[16],false,L"INZONE Buds · 右耳");
            add(r[18],false,L"INZONE Buds · 充电盒");
            return out.count!=0;
        default: return false;
    }
}
