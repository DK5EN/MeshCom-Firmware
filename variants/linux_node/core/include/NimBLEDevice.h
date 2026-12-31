#pragma once
// A node on a PC has no Bluetooth. The build sets MeshCom's own switch DISABLE_BLE ("board without a usable
// BLE controller"), so the firmware never starts the stack. Its main file still names the NimBLE-Arduino
// classes outside that switch: these are those names, enough to compile, every call answers "not there".
#include <cstdint>
#include <string>
#include <vector>

#define BLE_HS_ENOMEM 6
#define BLE_HS_ENOTCONN 7
#define BLE_HS_IO_DISPLAY_ONLY 0
struct os_mbuf;
inline os_mbuf *ble_hs_mbuf_from_flat(const void *, uint16_t) { return nullptr; }
inline int ble_gatts_notify_custom(uint16_t, uint16_t, os_mbuf *) { return BLE_HS_ENOTCONN; }
inline uint16_t ble_att_mtu(uint16_t) { return 0; }
inline int os_msys_num_free(void) { return 0; }

struct NimBLEAddress {
    std::string toString() const { return ""; }
};
struct NimBLEConnInfo {
    uint16_t getConnHandle() const { return 0; }
    NimBLEAddress getAddress() const { return {}; }
    uint16_t getConnInterval() const { return 0; }
    uint16_t getConnLatency() const { return 0; }
    uint16_t getConnTimeout() const { return 0; }
    bool isEncrypted() const { return false; }
};
struct NimBLEAttValue {
    const uint8_t *data() const { return nullptr; }
    size_t size() const { return 0; }
};
class NimBLECharacteristic;
struct NimBLECharacteristicCallbacks {
    virtual ~NimBLECharacteristicCallbacks() {}
    virtual void onWrite(NimBLECharacteristic *, NimBLEConnInfo &) {}
};
class NimBLECharacteristic {
public:
    uint16_t getHandle() const { return 0; }
    size_t getLength() const { return 0; }
    NimBLEAttValue getValue() const { return {}; }
    bool setValue(const uint8_t *, size_t) { return false; }
    void setCallbacks(NimBLECharacteristicCallbacks *) {}
};
class NimBLEServer;
struct NimBLEServerCallbacks {
    virtual ~NimBLEServerCallbacks() {}
    virtual void onConnect(NimBLEServer *, NimBLEConnInfo &) {}
    virtual void onDisconnect(NimBLEServer *, NimBLEConnInfo &, int) {}
    virtual void onConnParamsUpdate(NimBLEConnInfo &) {}
    virtual void onMTUChange(uint16_t, NimBLEConnInfo &) {}
    virtual void onAuthenticationComplete(NimBLEConnInfo &) {}
    virtual uint32_t onPassKeyDisplay() { return 0; }
};
class NimBLEService {};
class NimBLEAdvertising {
public:
    bool start() { return false; }
};
class NimBLEServer {
public:
    int getConnectedCount() const { return 0; }
    void advertiseOnDisconnect(bool) {}
    std::vector<uint16_t> getPeerDevices() const { return {}; }
    bool disconnect(uint16_t) { return false; }
    bool startAdvertising() { return false; }
    void updateConnParams(uint16_t, uint16_t, uint16_t, uint16_t, uint16_t) {}
};
struct NimBLEDevice {
    static bool deinit(bool) { return true; }
    static bool stopAdvertising() { return true; }
    static NimBLEAdvertising *getAdvertising() {
        static NimBLEAdvertising none;
        return &none;
    }
};
