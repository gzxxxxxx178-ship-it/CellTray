#include "CellTray.h"
#include <cfgmgr32.h>
#include <bluetoothapis.h>
#include <initguid.h>
#include <devpkey.h>
#include <bluetoothleapis.h>

static const DEVPROPKEY battery = {{0x104ea319,0x6ee2,0x4701,{0xbd,0x47,0x8d,0xdb,0xf4,0x25,0xbb,0xe5}},2};
static const DEVPROPKEY connected = {{0x83da6326,0x97a6,0x4088,{0x94,0x53,0xa1,0x92,0x3f,0x57,0x3b,0x29}},15};

static bool matches(BTH_LE_UUID id, USHORT shortId) {
    GUID full{shortId,0,0x1000,{0x80,0,0,0x80,0x5f,0x9b,0x34,0xfb}};
    return id.IsShortUuid ? id.Value.ShortUuid == shortId : IsEqualGUID(full, id.Value.LongUuid);
}

static int gatt(const wchar_t *id) {
    wchar_t paths[2048]{};
    GUID iface = GUID_BLUETOOTHLE_DEVICE_INTERFACE;
    if (CM_Get_Device_Interface_ListW(&iface, const_cast<wchar_t *>(id),
                                      paths, ARRAYSIZE(paths), 0) != CR_SUCCESS) return -1;
    for (auto path = paths; *path; path += wcslen(path) + 1) {
        Handle h(CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                             nullptr, OPEN_EXISTING, 0, nullptr));
        if (!h.valid()) continue;
        BTH_LE_GATT_SERVICE services[64];
        USHORT n = 0;
        if (FAILED(BluetoothGATTGetServices(h.h, ARRAYSIZE(services), services, &n, 0))) continue;
        for (int i = 0; i < n; ++i) {
            if (!matches(services[i].ServiceUuid, 0x180f)) continue;
            BTH_LE_GATT_CHARACTERISTIC chars[32];
            USHORT count = 0;
            if (FAILED(BluetoothGATTGetCharacteristics(h.h, &services[i], ARRAYSIZE(chars), chars, &count, 0))) continue;
            for (int k = 0; k < count; ++k) {
                if (!chars[k].IsReadable || !matches(chars[k].CharacteristicUuid, 0x2a19)) continue;
                BTH_LE_GATT_CHARACTERISTIC_VALUE v{};
                USHORT size = 0;
                if (SUCCEEDED(BluetoothGATTGetCharacteristicValue(h.h, &chars[k], sizeof v, &v, &size,
                    BLUETOOTH_GATT_FLAG_FORCE_READ_FROM_DEVICE)) && v.DataSize == 1 && v.Data[0] <= 100)
                    return v.Data[0];
            }
        }
    }
    return -1;
}

static DEVPROPTYPE property(DEVINST node, const DEVPROPKEY &key, void *dest, ULONG len) {
    DEVPROPTYPE type = 0;
    if (CM_Get_DevNode_PropertyW(node, &key, &type, (PBYTE)dest, &len, 0) != CR_SUCCESS) return 0;
    return type;
}

static bool has(const wchar_t *s, const wchar_t *part) {
    return FindStringOrdinal(FIND_FROMSTART, s, -1, part, -1, TRUE) >= 0;
}

struct Group {
    GUID key{};
    Device d;
    wchar_t le[MAX_DEVICE_ID_LEN]{};
    bool root = false, online = false;
    ULONGLONG classic = 0;
};

// Classic headsets may expose a battery on a service node while the PnP
// connection flag is unavailable. Enumerate connected devices without inquiry.
static void includeClassic(Group *groups, int count) {
    BLUETOOTH_DEVICE_SEARCH_PARAMS params{};
    params.dwSize=sizeof params;
    params.fReturnConnected=TRUE;
    BLUETOOTH_DEVICE_INFO d{};
    d.dwSize=sizeof d;
    auto list=BluetoothFindFirstDevice(&params,&d);
    if (!list) return;
    do {
        if (!d.fConnected || !d.Address.ullLong) continue;
        for (int i=0;i<count;++i) {
            auto &g=groups[i];
            if (g.classic!=d.Address.ullLong) continue;
            g.online=true;
            if (d.szName[0]) StringCchCopyW(g.d.name,128,d.szName);
            unsigned major=(d.ulClassofDevice>>8)&31;
            if (major==4) g.d.kind=Audio;
            if (major==5 && (d.ulClassofDevice&0xc0)==0x40) g.d.kind=Keyboard;
            if (major==5 && (d.ulClassofDevice&0xc0)==0x80) g.d.kind=Mouse;
        }
    } while (BluetoothFindNextDevice(list,&d));
    BluetoothFindDeviceClose(list);
}

void readBluetooth(Snapshot &out) {
    // A paired device can stay installed while offline. Only show connected
    // groups, matching service-node readings to their root by container ID.
    ULONG len = 0;
    const ULONG present = CM_GETIDLIST_FILTER_PRESENT;
    if (CM_Get_Device_ID_List_SizeW(&len, nullptr, present) != CR_SUCCESS) { out.error = true; return; }
    auto ids = (wchar_t *)calloc(len, sizeof(wchar_t));
    if (!ids || CM_Get_Device_ID_ListW(nullptr, ids, len, present) != CR_SUCCESS) {
        free(ids); out.error = true; return;
    }
    Group groups[64];
    int count = 0;
    bool classic=false;
    GUID empty{}, local{0,0,0,{0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff}};
    for (auto p = ids; *p; p += wcslen(p) + 1) {
        if (_wcsnicmp(p, L"BTH", 3)) continue;
        DEVINST node;
        if (CM_Locate_DevNodeW(&node, p, 0) != CR_SUCCESS) continue;
        GUID container{};
        if (property(node, DEVPKEY_Device_ContainerId, &container, sizeof container) != DEVPROP_TYPE_GUID ||
            IsEqualGUID(container,empty) || IsEqualGUID(container,local)) continue;
        int i = 0;
        while (i < count && !IsEqualGUID(container,groups[i].key)) ++i;
        if (i == count) {
            if (count == ARRAYSIZE(groups)) continue;
            groups[count++].key = container;
        }
        auto &g = groups[i];
        bool le = !_wcsnicmp(p, L"BTHLE\\DEV_", 10);
        if (le || !_wcsnicmp(p, L"BTHENUM\\DEV_", 12)) {
            g.root = true;
            if (le) StringCchCopyW(g.le, ARRAYSIZE(g.le), p);
            else { g.classic=_wcstoui64(p+12,nullptr,16); classic=true; }
            if (!g.d.name[0]) property(node, DEVPKEY_NAME, g.d.name, sizeof g.d.name);
        }
        BYTE online = 0;
        if (property(node, connected, &online, 1) == DEVPROP_TYPE_BOOLEAN && online) g.online = true;
        DWORD value = 0;
        auto type = property(node, battery, &value, sizeof value);
        if ((type == DEVPROP_TYPE_BYTE || type == DEVPROP_TYPE_UINT32) && value <= 100) g.d.level = int(value);
        if (has(p,L"0000110b-") || has(p,L"0000111e-") || has(p,L"00001108-")) g.d.kind = Audio;
    }
    free(ids);
    if (classic) includeClassic(groups,count);
    for (int i = 0; i < count; ++i) {
        auto &g = groups[i];
        if (!g.root || !g.online) continue;
        auto &d = g.d;
        d.bluetooth = true;
        d.container = g.key;
        if (d.level < 0 && g.le[0]) d.level = gatt(g.le);
        auto name = d.name;
        if (!name[0]) StringCchCopyW(name, ARRAYSIZE(d.name), L"蓝牙设备");
        if (has(name,L"mouse") || has(name,L"鼠标") || has(name,L"MX Master") || has(name,L"MX Anywhere")) d.kind = Mouse;
        else if (has(name,L"keyboard") || has(name,L"键盘") || has(name,L"MX Keys")) d.kind = Keyboard;
        else if (has(name,L"head") || has(name,L"ear") || has(name,L"pods") || has(name,L"buds") ||
                 has(name,L"耳机") || has(name,L"WH-") || has(name,L"WF-") || has(name,L"音箱")) d.kind = Audio;
        out.add(d);
    }
}
