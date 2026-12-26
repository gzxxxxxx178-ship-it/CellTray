#pragma once
#include "CellTray.h"

enum class Protocol : BYTE {
    Dareu, Compx, Pulsar, Near, McMouse, Rapoo, Aula, Ajazz, Sonix, McKey, McQhw, RogKey, RogMouse, Arctis1, Arctis7, Plus, Nova5, Nova7, NovaPro, Aerox, Cloud3, Cloud3S, Cloud2, Flight2, FlightS, Alpha, CorsairVoid, Bragi, Slip, McAudio, McAudio2, RzAudio, Inzone, Rong, Razer, Count
};
struct Product {
    WORD vid, pid;
    Protocol protocol;
    Kind kind;
    BYTE arg;
    const wchar_t *name;
    bool cable;
};
struct Channel {
    USHORT page, usage, input, output, feature;
    int iface;
};
enum class Mode { Output, Feature, Listen };
struct Query {
    Mode mode = Mode::Output;
    BYTE data[128]{};
    unsigned length = 0;
};
struct Readings {
    Device items[3];
    int count = 0;
};
const Product *findProduct(WORD vid, WORD pid);
const Product *allProducts(size_t &count);
bool prepare(const Product &, Channel, Query &, WORD transaction);
bool decode(const Product &, const Query &, const BYTE *data, size_t size, Readings &result);
bool readProduct(const wchar_t *path, const Product &, const Query &, Channel, Readings &);
int scaleHid(ULONG value, LONG lo, LONG hi);
inline bool completeReport(BYTE report, DWORD actual, DWORD length) {
    return length && (actual == length || (report == 0 && actual == length-1));
}
