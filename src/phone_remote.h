#pragma once
#include <atomic>
#include <BLEDevice.h>
#include <BLEHIDDevice.h>
#include <BLESecurity.h>

std::atomic<bool> remoteEnabled{false},remoteConnected{false},remoteAuthenticated{false},remoteAdvertiseRequested{false};
bool remoteReady=false,remoteAdvertising=false;
uint32_t remoteAdvertiseAt=0,remoteReleaseAt=0;
BLEServer* remoteServer=nullptr;
BLEHIDDevice* remoteHid=nullptr;
BLECharacteristic* remoteInput=nullptr;
const char* remoteActions[]={"Play / pause","Next track","Previous track","Volume up","Volume down","Camera shutter"};
const uint16_t remoteUsages[]={0xCD,0xB5,0xB6,0xE9,0xEA,0xE9};
int remoteSelection=0;
class RemoteServerCallbacks:public BLEServerCallbacks {
  void onConnect(BLEServer* server,esp_ble_gatts_cb_param_t* p) override {
    if(!remoteEnabled) { server->disconnect(p->connect.conn_id); return; }
    remoteConnected=true; remoteAuthenticated=false;
    esp_ble_set_encryption(p->connect.remote_bda,ESP_BLE_SEC_ENCRYPT);
  }
  void onDisconnect(BLEServer*) override { remoteConnected=false; remoteAuthenticated=false; remoteAdvertiseRequested=true; }
};
class RemoteSecurity:public BLESecurityCallbacks {
  uint32_t onPassKeyRequest() override { return 0; }
  void onPassKeyNotify(uint32_t) override {}
  bool onSecurityRequest() override { return remoteEnabled; }
  void onAuthenticationComplete(esp_ble_auth_cmpl_t p) override { remoteAuthenticated=p.success && remoteEnabled; }
  bool onConfirmPIN(uint32_t) override { return remoteEnabled; }
};
RemoteServerCallbacks remoteCallbacks;
RemoteSecurity remoteSecurity;
bool startRemote() {
  if(!initBLE()) return false;
  if(!remoteReady) {
    remoteServer=BLEDevice::createServer(); remoteServer->setCallbacks(&remoteCallbacks);
    remoteHid=new BLEHIDDevice(remoteServer);
    remoteInput=remoteHid->inputReport(1);
    remoteInput->setAccessPermissions(ESP_GATT_PERM_READ_ENCRYPTED|ESP_GATT_PERM_WRITE_ENCRYPTED);
    // A single 16-bit Consumer Control usage: media and volume keys only.
    static uint8_t report[]={0x05,0x0C,0x09,0x01,0xA1,0x01,0x85,0x01,0x15,0x00,0x26,0xFF,0x03,0x19,0x00,0x2A,0xFF,0x03,0x75,0x10,0x95,0x01,0x81,0x00,0xC0};
    remoteHid->manufacturer()->setValue("Pocket Explorer");
    uint8_t pnp[]={2,0x3A,0x30,0x67,0x81,0x00,0x02};
    remoteHid->deviceInfo()->getCharacteristic(BLEUUID((uint16_t)0x2A50))->setValue(pnp,sizeof(pnp));
    remoteHid->hidInfo(0,1); remoteHid->reportMap(report,sizeof(report));
    remoteHid->startServices();
    BLESecurity security; security.setAuthenticationMode(ESP_LE_AUTH_REQ_SC_BOND); security.setCapability(ESP_IO_CAP_NONE);
    security.setInitEncryptionKey(ESP_BLE_ENC_KEY_MASK|ESP_BLE_ID_KEY_MASK); security.setRespEncryptionKey(ESP_BLE_ENC_KEY_MASK|ESP_BLE_ID_KEY_MASK);
    BLEDevice::setSecurityCallbacks(&remoteSecurity); BLEDevice::setEncryptionLevel(ESP_BLE_SEC_ENCRYPT);
    auto advertising=BLEDevice::getAdvertising(); advertising->setAppearance(GENERIC_HID);
    advertising->addServiceUUID(remoteHid->hidService()->getUUID()); advertising->setScanResponse(true);
    remoteReady=true;
  }
  remoteEnabled=true; remoteAdvertising=true; remoteAdvertiseRequested=false; BLEDevice::startAdvertising(); return true;
}
void stopRemote() {
  remoteEnabled=false; remoteAdvertiseRequested=false;
  if(!remoteReady) return;
  if(remoteReleaseAt && remoteConnected) { uint8_t release[2]={}; remoteInput->setValue(release,2); remoteInput->notify(); }
  remoteReleaseAt=0;
  BLEDevice::getAdvertising()->stop(); remoteAdvertising=false;
  if(remoteConnected) remoteServer->disconnect(remoteServer->getConnId());
  remoteAuthenticated=false;
}
bool sendRemote(int action) {
  if(action<0 || action>=6 || !remoteEnabled || !remoteConnected || !remoteAuthenticated || remoteReleaseAt) return false;
  uint16_t usage=remoteUsages[action]; uint8_t report[]={uint8_t(usage),uint8_t(usage>>8)};
  remoteInput->setValue(report,sizeof(report)); remoteInput->notify(); remoteReleaseAt=millis()+50; return true;
}
void pollRemote() {
  if(remoteReleaseAt && (int32_t)(millis()-remoteReleaseAt)>=0) {
    if(remoteConnected) { uint8_t release[2]={}; remoteInput->setValue(release,2); remoteInput->notify(); }
    remoteReleaseAt=0;
  }
  if(remoteEnabled && remoteReady && !remoteConnected && remoteAdvertiseRequested.exchange(false)) {
    BLEDevice::startAdvertising();
  }
}
