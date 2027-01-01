#include "BluetoothMouse.h"
#include <atomic>
#include <BLEDevice.h>
#include <BLEHIDDevice.h>

namespace BluetoothMouse {
namespace {
// Report ID 1 is carried in the BLE Report Reference descriptor.
// The input characteristic contains just the two button bits, padding and X/Y.
uint8_t reportMap[] = {
    0x05, 0x01, 0x09, 0x02, 0xA1, 0x01, // Generic Desktop, Mouse, Application
    0x85, 0x01, 0x09, 0x01, 0xA1, 0x00, // Report 1, Pointer, Physical
    0x05, 0x09, 0x19, 0x01, 0x29, 0x02, // Buttons 1-2
    0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x02, 0x81, 0x02,
    0x75, 0x06, 0x95, 0x01, 0x81, 0x03, // Padding
    0x05, 0x01, 0x09, 0x30, 0x09, 0x31, // X, Y
    0x15, 0x81, 0x25, 0x7F, 0x75, 0x08, 0x95, 0x02, 0x81, 0x06, // Relative
    0xC0, 0xC0
};

BLEServer *server = nullptr;
BLECharacteristic *input;
BLE2902 *subscription;
std::atomic<bool> active{false}, encrypted{false}, advertise{false};
std::atomic<int> connection{-1};
uint8_t lastButtons = 0;

void clearReport() {
  uint8_t neutral[3] = {};
  input->setValue(neutral, sizeof(neutral));
  lastButtons = 0;
}

class Callbacks : public BLEServerCallbacks, public BLECharacteristicCallbacks {
  void onConnect(BLEServer *host, esp_ble_gatts_cb_param_t *event) override {
    encrypted = false;
    connection = event->connect.conn_id;
    if (!active)
      host->disconnect(event->connect.conn_id);
  }

  void onDisconnect(BLEServer *) override {
    encrypted = false;
    connection = -1;
    advertise = true;
  }

  void onStatus(BLECharacteristic *, Status status, uint32_t) override {
    sent = status == Status::SUCCESS_NOTIFY;
  }

public:
  bool sent = false;
} callbacks;

void securityEvent(esp_gap_ble_cb_event_t event, esp_ble_gap_cb_param_t *param) {
  if (event == ESP_GAP_BLE_AUTH_CMPL_EVT) {
    const int id = connection;
    if (id < 0)
      return;
    if (!param->ble_security.auth_cmpl.success) {
      encrypted = false;
      server->disconnect(id);
      return;
    }
    // A paired computer asks for reports once and expects that to be remembered,
    // but the library forgets it on every reset. Restore it before sending. A
    // computer that is only now pairing asks for itself right after this.
    subscription->setNotifications(true);
    encrypted = true;
  }
}

void initialize() {
  BLEDevice::init(Name);
  BLEDevice::setEncryptionLevel(ESP_BLE_SEC_ENCRYPT);
  BLEDevice::setCustomGapHandler(securityEvent);
  BLESecurity security;
  security.setAuthenticationMode(ESP_LE_AUTH_REQ_SC_BOND);
  security.setCapability(ESP_IO_CAP_NONE);
  security.setInitEncryptionKey(ESP_BLE_ENC_KEY_MASK | ESP_BLE_ID_KEY_MASK);
  security.setRespEncryptionKey(ESP_BLE_ENC_KEY_MASK | ESP_BLE_ID_KEY_MASK);
  server = BLEDevice::createServer();
  server->setCallbacks(&callbacks);
  static BLEHIDDevice hid(server);
  input = hid.inputReport(1);
  input->setCallbacks(&callbacks);
  subscription = static_cast<BLE2902 *>(input->getDescriptorByUUID(BLEUUID(uint16_t(0x2902))));
  clearReport();
  hid.hidInfo(0, 0x02);
  hid.pnp(0x01, 0xE502, 0x0100, 0x0001); // ESP32 vendor 0x02E5, little endian
  hid.reportMap(reportMap, sizeof(reportMap));
  hid.startServices();
  hid.setBatteryLevel(100); // USB power, no battery gauge

  BLEAdvertising *advertising = server->getAdvertising();
  advertising->setAppearance(HID_MOUSE);
  advertising->addServiceUUID(hid.hidService()->getUUID());
  advertising->setMinPreferred(0x0C);
  advertising->setMaxPreferred(0x18);
}
}

void open() {
  // Keep one service instance across app launches. Only advertise in Mouse.
  if (!server)
    initialize();
  active = true;
  advertise = true;
}

bool linked() { return active && connection >= 0; }

bool ready() {
  if (!active)
    return false;
  if (advertise.exchange(false) && connection < 0) {
    // A new host must never read the last drag or motion from an old link.
    clearReport();
    server->startAdvertising();
  }
  if (connection < 0 || !encrypted || !subscription->getNotifications()) {
    lastButtons = 0;
    return false;
  }
  return true;
}

void send(uint8_t buttons, MouseDelta delta) {
  if (buttons == lastButtons && !delta.x && !delta.y)
    return;
  uint8_t report[] = {buttons, uint8_t(delta.x), uint8_t(delta.y)};
  input->setValue(report, sizeof(report));
  callbacks.sent = false;
  input->notify();
  // A failed press or release will be retried on the next update.
  if (callbacks.sent)
    lastButtons = buttons;
}

void close() {
  if (encrypted && connection >= 0 && subscription->getNotifications())
    send(0);
  active = false;
  BLEDevice::stopAdvertising();
  const int id = connection;
  if (id >= 0)
    server->disconnect(id);
  lastButtons = 0;
}
}
