// Raytac MDBT50Q-RX, Adafruit board package 1.7.0, S140 6.1.1.
#include <bluefruit.h>
#include <Adafruit_TinyUSB.h>
#include "pairing_clicks.h"
#include "write_reply.h"
#include "input_profile.h"

static const uint8_t keyboardDesc[]={TUD_HID_REPORT_DESC_KEYBOARD()};
static const uint8_t mouseDesc[]={TUD_HID_REPORT_DESC_MOUSE(HID_REPORT_ID(1)), TUD_HID_REPORT_DESC_CONSUMER(HID_REPORT_ID(2))};
static Adafruit_USBD_HID keyboard(keyboardDesc,sizeof keyboardDesc,HID_ITF_PROTOCOL_KEYBOARD);
static Adafruit_USBD_HID mouse(mouseDesc,sizeof mouseDesc,HID_ITF_PROTOCOL_MOUSE);
static uint8_t expandedDesc[sizeof mouseDesc+ReceiverInputProfile::maxDescriptor];
static ReceiverInputProfile activeProfile, stagedProfile;
enum ProfileState { idle, staging, applying, detached, enumerating, rejected };
static volatile ProfileState profileState=idle;
static volatile bool awaitingCommit;
static uint8_t expectedFields;
static volatile uint8_t extensionReleases;
static uint32_t detachedAt;

// Replace the BSP startup hook before attachment. Its default adds a CDC port.
extern "C" void __wrap_TinyUSB_Device_Init(uint8_t port) {
  TinyUSBDevice.clearConfiguration();
  TinyUSBDevice.setProductDescriptor("Keyboard and Mouse");
  if(keyboard.begin() && mouse.begin()) TinyUSB_Port_InitDevice(port);
}

// Bluefruit takes 128-bit UUID bytes in wire (least significant first) order.
static const uint8_t serviceId[]={0x41,0xb4,0x92,0x27,0x72,0x0e,0x4d,0xa1,0xbf,0x48,0x35,0xda,1,0,0x9c,0xb5};
static const uint8_t inputId[]={0x41,0xb4,0x92,0x27,0x72,0x0e,0x4d,0xa1,0xbf,0x48,0x35,0xda,2,0,0x9c,0xb5};
static const uint8_t mediaId[]={0x41,0xb4,0x92,0x27,0x72,0x0e,0x4d,0xa1,0xbf,0x48,0x35,0xda,3,0,0x9c,0xb5};
static BLECharacteristic mediaInput(mediaId);
static const uint8_t profileId[]={0x41,0xb4,0x92,0x27,0x72,0x0e,0x4d,0xa1,0xbf,0x48,0x35,0xda,4,0,0x9c,0xb5};
static const uint8_t reportId[]={0x41,0xb4,0x92,0x27,0x72,0x0e,0x4d,0xa1,0xbf,0x48,0x35,0xda,5,0,0x9c,0xb5};
static BLECharacteristic profileControl(profileId),reportInput(reportId);
static BLEService service(serviceId);
static BLECharacteristic input(inputId);
static uint32_t openedAt;
static bool windowOpen;
static volatile uint16_t admitted=BLE_CONN_HANDLE_INVALID;
static volatile bool neutralKeys=true,neutralMouse=true,neutralMedia=true;
static void releaseAll() {
  neutralKeys=neutralMouse=neutralMedia=true;
  extensionReleases=0x3f;
}

static bool updatingProfile() {
  return profileState==applying || profileState==detached || profileState==enumerating;
}

static uint16_t profileCommand(const uint8_t* p,unsigned size) {
  if(!size)return BLE_GATT_STATUS_ATTERR_INVALID_ATT_VAL_LENGTH;
  if(updatingProfile())return BLE_GATT_STATUS_ATTERR_INSUF_RESOURCES;
  if(size==3 && p[0]==1 && p[1]==1 && p[2]<=ReceiverInputProfile::maxFields){
    expectedFields=p[2];stagedProfile.count=0;profileState=staging;return BLE_GATT_STATUS_SUCCESS;
  }
  if(p[0]==2 && profileState==staging && stagedProfile.count<expectedFields && stagedProfile.append(p,size))return BLE_GATT_STATUS_SUCCESS;
  if(size==1 && p[0]==3 && profileState==staging && stagedProfile.count==expectedFields && stagedProfile.complete()){
    if(!activeProfile.same(stagedProfile)){
      awaitingCommit=true;
      profileState=applying;
      return BLE_GATT_STATUS_ATTERR_INSUF_RESOURCES;
    }
    awaitingCommit=false;profileState=idle;return BLE_GATT_STATUS_SUCCESS;
  }
  return BLE_GATT_STATUS_ATTERR_INVALID_ATT_VAL_LENGTH;
}

static bool configureInterfaces(){
  TinyUSBDevice.clearConfiguration();
  TinyUSBDevice.setProductDescriptor("Keyboard and Mouse");
  return TinyUSBDevice.addInterface(keyboard) && TinyUSBDevice.addInterface(mouse);
}

static void serviceProfile() {
  if(profileState==applying){
    TinyUSBDevice.detach();detachedAt=millis();profileState=detached;
  }else if(profileState==detached && uint32_t(millis()-detachedAt)>=300){
    activeProfile=stagedProfile;
    memcpy(expandedDesc,mouseDesc,sizeof mouseDesc);
    const unsigned extra=activeProfile.encode(expandedDesc+sizeof mouseDesc,sizeof expandedDesc-sizeof mouseDesc);
    mouse.setReportDescriptor(expandedDesc,sizeof mouseDesc+extra);
    // The BSP caches report descriptor lengths in the USB configuration.
    // Rebuild that configuration while detached, reusing both HID instances.
    if(!configureInterfaces()){
      activeProfile.count=0;
      mouse.setReportDescriptor(mouseDesc,sizeof mouseDesc);
      configureInterfaces();
      releaseAll();profileState=awaitingCommit?rejected:idle;TinyUSBDevice.attach();return;
    }
    releaseAll();profileState=enumerating;TinyUSBDevice.attach();
  }else if(profileState==enumerating && tud_mounted()){
    // The acknowledged commit is retried after enumeration.
    taskENTER_CRITICAL();
    profileState=awaitingCommit?staging:idle;
    taskEXIT_CRITICAL();
  }
}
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
    awaitingCommit=false;
    if(profileState==staging || profileState==rejected)profileState=idle;
    releaseAll();
  }
}

// The report ID selects a USB interface; payload bytes already use the host layout.
static uint16_t forwardUsb(uint8_t id,const uint8_t* data,unsigned length){
  if(profileState!=idle || neutralKeys || neutralMouse || neutralMedia || extensionReleases ||
     !tud_mounted() || tud_suspended())return BLE_GATT_STATUS_ATTERR_INSUF_RESOURCES;
  const unsigned expected=id==0?8:id==1?5:id==2?2:activeProfile.reportBytes(id);
  if(!expected || length!=expected || (id==0 && data[1]))return BLE_GATT_STATUS_ATTERR_INVALID_ATT_VAL_LENGTH;
  const bool boot=mouse.getProtocol()==HID_PROTOCOL_BOOT;
  if(boot && id>1)return BLE_GATT_STATUS_ATTERR_REQUEST_NOT_SUPPORTED;
  bool sent;
  if(id==0)sent=keyboard.ready() && keyboard.sendReport(0,data,length);
  else sent=mouse.ready() && mouse.sendReport(boot?0:id,data,boot?3:length);
  return sent?BLE_GATT_STATUS_SUCCESS:BLE_GATT_STATUS_ATTERR_INSUF_RESOURCES;
}

static void writeReport(uint16_t handle,BLECharacteristic* characteristic,ble_gatts_evt_write_t* req) {
  ble_gatts_rw_authorize_reply_params_t reply{};
  reply.type=BLE_GATTS_AUTHORIZE_TYPE_WRITE;
  auto& status=reply.params.write.gatt_status;
  auto* link=Bluefruit.Connection(handle);
  status=BLE_GATT_STATUS_ATTERR_INSUF_AUTHENTICATION;
  if(handle==admitted && link && link->bonded() && link->getSecureMode().sm==1 && link->getSecureMode().lv>=2) {
    status=BLE_GATT_STATUS_ATTERR_INVALID_ATT_VAL_LENGTH;
    const uint8_t* p=req->data;
    if(!req->offset && characteristic==&profileControl){
      status=profileCommand(p,req->len);
    }else if(!req->offset && req->len>=2){
      if(characteristic==&reportInput)status=forwardUsb(p[0],p+1,req->len-1);
      else if(characteristic==&input && p[0]==1)status=forwardUsb(0,p+1,req->len-1);
      else if(characteristic==&input && p[0]==2 && req->len==5 && !(p[1]&0xe0)){
        const uint8_t report[]{p[1],p[2],p[3],p[4],0};
        status=forwardUsb(1,report,sizeof report);
      }else if(characteristic==&mediaInput && p[0]==3 && req->len==3 && p[2]<=3)
        status=forwardUsb(2,p+1,2);
    }
  }
  finishReceiverWrite(handle,*req,reply,sd_ble_gatts_rw_authorize_reply,[](uint16_t failedHandle) {
    // USB may already have accepted a key-down. Release it even if the
    // controller never delivers the disconnection event.
    admitted=BLE_CONN_HANDLE_INVALID;
    releaseAll();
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
  mediaInput.setProperties(CHR_PROPS_WRITE);
  mediaInput.setPermission(SECMODE_NO_ACCESS,SECMODE_ENC_NO_MITM);
  mediaInput.setFixedLen(3);
  mediaInput.setWriteAuthorizeCallback(writeReport,false);
  if(mediaInput.begin()!=ERROR_NONE)return;
  BLECharacteristic* extensionChars[]={&profileControl,&reportInput};
  for(auto* characteristic : extensionChars){
    characteristic->setProperties(CHR_PROPS_WRITE);
    characteristic->setPermission(SECMODE_NO_ACCESS,SECMODE_ENC_NO_MITM);
    characteristic->setMaxLen(20);
    characteristic->setWriteAuthorizeCallback(writeReport,false);
    if(characteristic->begin()!=ERROR_NONE)return;
  }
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
  serviceProfile();
  static uint8_t zero[ReceiverInputProfile::maxBytes]{};
  if(!tud_mounted() || tud_suspended())releaseAll();
  else {
    if(neutralKeys && keyboard.ready() && keyboard.sendReport(0,zero,8))neutralKeys=false;
    const bool boot=mouse.getProtocol()==HID_PROTOCOL_BOOT;
    if(neutralMouse && mouse.ready() && mouse.sendReport(boot?0:1,zero,boot?3:5))neutralMouse=false;
    if(neutralMedia && (boot || (mouse.ready() && mouse.sendReport(2,zero,2))))neutralMedia=false;
    for(uint8_t id=3;extensionReleases && id<=8;id++){
      const uint8_t mask=1u<<(id-3);
      if(!(extensionReleases&mask))continue;
      const auto size=activeProfile.reportBytes(id);
      if(!size || boot || (mouse.ready() && mouse.sendReport(id,zero,size)))extensionReleases&=~mask;
    }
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
