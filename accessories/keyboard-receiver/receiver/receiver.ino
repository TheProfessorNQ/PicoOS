// Raytac MDBT50Q-RX, Adafruit board package 1.7.0, S140 6.1.1.
#include <bluefruit.h>
#include <Adafruit_TinyUSB.h>
#include "pairing_clicks.h"
#include "write_reply.h"

static const uint8_t keyboardDesc[]={TUD_HID_REPORT_DESC_KEYBOARD()};
static const uint8_t mouseDesc[]={TUD_HID_REPORT_DESC_MOUSE()};
static Adafruit_USBD_HID keyboard(keyboardDesc,sizeof keyboardDesc,HID_ITF_PROTOCOL_KEYBOARD);
static Adafruit_USBD_HID mouse(mouseDesc,sizeof mouseDesc,HID_ITF_PROTOCOL_MOUSE);

// Replace the BSP startup hook before attachment. Its default adds a CDC port.
extern "C" void __wrap_TinyUSB_Device_Init(uint8_t port) {
  TinyUSBDevice.clearConfiguration();
  TinyUSBDevice.setProductDescriptor("Keyboard and Mouse");
  if(keyboard.begin() && mouse.begin()) TinyUSB_Port_InitDevice(port);
}

// Bluefruit takes 128-bit UUID bytes in wire (least significant first) order.
static const uint8_t serviceId[]={0x41,0xb4,0x92,0x27,0x72,0x0e,0x4d,0xa1,0xbf,0x48,0x35,0xda,1,0,0x9c,0xb5};
static const uint8_t inputId[]={0x41,0xb4,0x92,0x27,0x72,0x0e,0x4d,0xa1,0xbf,0x48,0x35,0xda,2,0,0x9c,0xb5};
static BLEService service(serviceId);
static BLECharacteristic input(inputId);
static uint32_t openedAt;
static bool windowOpen;
static volatile uint16_t admitted=BLE_CONN_HANDLE_INVALID;
static volatile bool neutralKeys=true,neutralMouse=true;
// Called from the button task and the SoftDevice event task. A triple click grants
// exactly one new security exchange, including a re-pair of an existing peer.
static bool pairingWindow(bool consume) {
  taskENTER_CRITICAL();
  if (windowOpen && uint32_t(millis() - openedAt) >= 30000) windowOpen = false;
  const bool open = windowOpen;
  if (consume) windowOpen = false;
  taskEXIT_CRITICAL();
  return open;
}

static void linkEvent(ble_evt_t* event) {
  const auto handle = event->evt.gap_evt.conn_handle;
  if (event->header.evt_id == BLE_GAP_EVT_CONNECTED) {
    auto* link = Bluefruit.Connection(handle);
    bond_keys_t keys{};
    if (link && ((link->loadBondKey(&keys) && keys.own_enc.enc_info.lesc) || pairingWindow(false)))
      admitted = handle;
    else Bluefruit.disconnect(handle);
  } else if (event->header.evt_id == BLE_GAP_EVT_DISCONNECTED) {
    admitted = BLE_CONN_HANDLE_INVALID;
    neutralKeys = neutralMouse = true;
  }
}

static void writeReport(uint16_t handle,BLECharacteristic*,ble_gatts_evt_write_t* req) {
  ble_gatts_rw_authorize_reply_params_t reply{};
  reply.type=BLE_GATTS_AUTHORIZE_TYPE_WRITE;
  auto& status=reply.params.write.gatt_status;
  auto* link=Bluefruit.Connection(handle);
  status=BLE_GATT_STATUS_ATTERR_INSUF_AUTHENTICATION;
  if(handle==admitted && link && link->bonded() && link->getSecureMode().sm==1 && link->getSecureMode().lv>=2) {
    status=BLE_GATT_STATUS_ATTERR_INVALID_ATT_VAL_LENGTH;
    const uint8_t* p=req->data;
    const bool key=req->len==9 && p[0]==1 && p[2]==0;
    const bool pointer=req->len==5 && p[0]==2 && !(p[1]&0xe0);
    if(!req->offset && (key || pointer)) {
      bool sent=false;
      if(!neutralKeys && !neutralMouse && tud_mounted() && !tud_suspended()) {
        if(key && keyboard.ready()) sent=keyboard.sendReport(0,p+1,8);
        if(pointer && mouse.ready()) {
          uint8_t report[]{p[1],p[2],p[3],p[4],0};
          sent=mouse.sendReport(0,report,mouse.getProtocol()==HID_PROTOCOL_BOOT?3:5);
        }
      }
      status=sent?BLE_GATT_STATUS_SUCCESS:BLE_GATT_STATUS_ATTERR_INSUF_RESOURCES;
    }
  }
  finishReceiverWrite(handle,*req,reply,sd_ble_gatts_rw_authorize_reply,[](uint16_t failedHandle) {
    // USB may already have accepted a key-down. Release it even if the
    // controller never delivers the disconnection event.
    admitted=BLE_CONN_HANDLE_INVALID;
    neutralKeys=neutralMouse=true;
    Bluefruit.disconnect(failedHandle);
  });
}
void setup() {
  pinMode(PIN_BUTTON1,INPUT_PULLUP);
  Bluefruit.autoConnLed(false);
  if(!Bluefruit.begin(1,0))return;
  static char name[20];
  snprintf(name,sizeof name,"PicoKey-%08lX",(unsigned long)NRF_FICR->DEVICEID[0]);
  Bluefruit.setName(name);
  Bluefruit.Security.setIOCaps(false,false,false);
  Bluefruit.Security.setMITM(false);
  Bluefruit.setEventCallback(linkEvent);
  if(service.begin()!=ERROR_NONE)return;
  input.setProperties(CHR_PROPS_WRITE);
  input.setPermission(SECMODE_NO_ACCESS,SECMODE_ENC_NO_MITM);
  input.setMaxLen(9);
  input.setWriteAuthorizeCallback(writeReport,false);
  if(input.begin()!=ERROR_NONE)return;
  Bluefruit.Advertising.addFlags(BLE_GAP_ADV_FLAGS_LE_ONLY_GENERAL_DISC_MODE);
  Bluefruit.Advertising.addName(); // visible even to non-active scans
  Bluefruit.ScanResponse.addService(service);
  Bluefruit.Advertising.restartOnDisconnect(true);
  Bluefruit.Advertising.setInterval(80,160);
  Bluefruit.Advertising.start(0);
}
void loop() {
  const bool down=digitalRead(PIN_BUTTON1)==LOW;
  static PairingClicks clicks(down);
  if (clicks.update(down, millis())) {
    taskENTER_CRITICAL();
    openedAt = millis();
    windowOpen = true;
    taskEXIT_CRITICAL();
  }
  digitalWrite(LED_BUILTIN, pairingWindow(false) ? LED_STATE_ON : !LED_STATE_ON);
  static uint8_t zero[8]{};
  if(!tud_mounted() || tud_suspended())neutralKeys=neutralMouse=true;
  else {
    if(neutralKeys && keyboard.ready() && keyboard.sendReport(0,zero,8))neutralKeys=false;
    if(neutralMouse && mouse.ready() && mouse.sendReport(0,zero,mouse.getProtocol()==HID_PROTOCOL_BOOT?3:5))neutralMouse=false;
  }
  delay(5);
}

extern "C" void __real__ZN11BLESecurity13_eventHandlerEP9ble_evt_t(BLESecurity*, ble_evt_t*);
extern "C" void __wrap__ZN11BLESecurity13_eventHandlerEP9ble_evt_t(BLESecurity* security, ble_evt_t* event) {
  if (event->header.evt_id == BLE_GAP_EVT_SEC_PARAMS_REQUEST) {
    const auto handle = event->evt.gap_evt.conn_handle;
    const auto& peer = event->evt.gap_evt.params.sec_params_request.peer_params;
    if (handle != admitted || !peer.bond || !peer.lesc || peer.max_key_size != 16 || !pairingWindow(true)) {
      sd_ble_gap_sec_params_reply(handle, BLE_GAP_SEC_STATUS_PAIRING_NOT_SUPP, nullptr, nullptr);
      return;
    }
  }
  __real__ZN11BLESecurity13_eventHandlerEP9ble_evt_t(security, event);
}
