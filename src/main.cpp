#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include <esp_bt.h>
#include <esp_wifi.h>
#include <esp_bt_main.h>
#include <esp_gap_ble_api.h>
#include <esp_heap_caps.h>
#include "display.h"
#include "orientation.h"
#include <BLEDevice.h>
#include <atomic>
#include "travel_logic.h"
#include "species.h"

Screen lcd;
MotionOrientation orientation;
WebServer web(80);
Preferences prefs;
enum Mode { HOME, WIFI_SCAN, BLE_SCAN, INFRARED, ROUTER, INFO, REMOTE, JOURNAL, NOTES, WORLD };
constexpr int MENU_COUNT=9;
Mode mode=HOME;
const char* labels[]={"Wi-Fi explorer","BLE explorer","IR remote","Travel connection","Device info","Phone remote","Trip journal","Offline notes","Radio World"};
int selection=0, cursor=0;
String apName, apPass, token, message="Ready", uplink;
bool apOK=false, nat=false, irOK=false;
std::atomic<bool> bleReady{false},bleInitStarted{false},bleInitComplete{false};
bool wifiBusy=false, bleBusy=false;
uint32_t nextScan=0, nextBleScan=0, nextDraw=0;
bool worldBluetooth=false;
uint32_t worldPhaseAt=0;
struct Radio {
  char name[33]={}, addr[18]={}, service[38]={};
  int rssi=-127, channel=0, auth=0, company=-1;
  uint16_t service16=0;
  uint32_t seen=0, historyAt=0, first=0;
  int8_t history[16]={}; uint8_t historyCount=0,historyHead=0;
  // Species clues. Wi-Fi extra bits: 1 11b, 2 11g, 4 11n, 8 Wi-Fi 6, 16 WPS,
  // 32 40 MHz, 64 locally administered BSSID. BLE: vendor/appearance/TX power.
  uint8_t species=SP_BLIP, extra=0; bool randomAddr=false;
  int16_t appearance=-1; int8_t txPower=127; int16_t vendorType=-1; uint16_t serviceData16=0;
};
// Radio World scanning options, saved in NVS.
struct WorldSettings { uint8_t sweep=1; bool bleActive=false, together=true; };
WorldSettings worldSettings;
const uint16_t SWEEP_DWELL_MS[3]={300,140,90};
const char* const SWEEP_NAMES[3]={"Gentle","Quick","Active"};
bool worldHunting=false;
uint32_t drawMs=0;
Radio wifiRows[48], wifiPrevious[48], bleRows[64];
String wifiFocus,bleFocus;
int wifiFocusChannel=0;
uint32_t wifiScanAt=0;
int wifiCount=0, bleCount=0;
portMUX_TYPE bleLock=portMUX_INITIALIZER_UNLOCKED;
std::atomic<bool> bleDone{false},bleWanted{false},bleScanRunning{false};
bool irRun=false, irExtended=false;
uint16_t irAddress=0;
int irCode=0x45, irEnd=0x45, irSent=0;
uint32_t irNext=0;
rmt_data_t pulses[128];

String json(String s) {
  String out="\"";
  for(size_t i=0;i<s.length();) {
    unsigned char c=s[i];
    if(c=='"'||c=='\\') { out+='\\'; out+=(char)c; i++; }
    else if(c>=128 && validUtf8Length((const uint8_t*)s.c_str()+i,s.length()-i)) {
      size_t count=validUtf8Length((const uint8_t*)s.c_str()+i,s.length()-i);
      for(size_t j=0;j<count;j++) out+=s[i++];
    } else if(c<32 || c>=128) { char b[7]; snprintf(b,sizeof(b),"\\u%04x",c); out+=b; i++; }
    else { out+=(char)c; i++; }
  }
  return out+'"';
}
String modeName() { return mode==HOME ? "Home" : labels[(int)mode-1]; }
void stopIR() { irRun=false; message="IR stopped"; }
bool transmitNEC(uint16_t address,uint8_t code,bool extended) {
  if(!irOK) return false;
  uint32_t data=(extended ? address : ((uint32_t)(uint8_t)address | ((uint32_t)(uint8_t)~address<<8))) |
    ((uint32_t)code<<16) | ((uint32_t)(uint8_t)~code<<24);
  pulses[0]={}; pulses[0].level0=1; pulses[0].duration0=9000; pulses[0].duration1=4500;
  for(int i=0;i<32;i++) { pulses[i+1]={}; pulses[i+1].level0=1; pulses[i+1].duration0=560; pulses[i+1].duration1=(data&(1UL<<i))?1690:560; }
  pulses[33]={}; pulses[33].level0=1; pulses[33].duration0=560; pulses[33].duration1=1000;
  return rmtWrite(9,pulses,34,150);
}
#include "travel_store.h"
#include "travel_network.h"
#include "packet_capture.h"
void historySample(Radio& r,int rssi,uint32_t now) {
  r.rssi=rssi; r.seen=now; if(!r.first) r.first=now;
  if(!r.historyCount || uint32_t(now-r.historyAt)>=1000) {
    r.history[r.historyHead]=constrain(rssi,-127,0); r.historyHead=(r.historyHead+1)%16;
    r.historyCount=min(16,int(r.historyCount)+1); r.historyAt=now;
  }
}
String historyJson(const Radio& r) {
  String out="[";
  for(int j=0;j<r.historyCount;j++) { if(j) out+=','; out+=String(r.history[(r.historyHead+16-r.historyCount+j)%16]); }
  return out+"]";
}
String lookJson(uint32_t id,uint8_t species,bool ble,int channel);
String statsJson(const char* address,uint32_t id,int rssi,bool ble,int auth,bool randomAddr,uint32_t first,uint8_t species);
String radioJson(const Radio& r,bool bluetooth) {
  uint32_t id=speciesHash(r.addr)^(bluetooth?0x9e3779b9u:0); char nick[24]; nickname(id,nick,sizeof(nick));
  String out="{\"name\":"+json(r.name)+",\"address\":"+json(r.addr)+",\"rssi\":"+String(r.rssi)+",\"age\":"+String((millis()-r.seen)/1000)+",\"history\":"+historyJson(r)+
    ",\"sp\":\""+SPECIES[r.species<SPECIES_COUNT?r.species:SP_BLIP].key+"\",\"nick\":"+json(nick)+",\"pers\":\""+personality(id).name+"\",\"shiny\":"+(shiny(id)?"true":"false")+
    ",\"known\":"+String(r.first?(millis()-r.first)/1000:0)+",\"extra\":"+String(r.extra)+",\"random\":"+(r.randomAddr?"true":"false")+",\"look\":"+lookJson(id,r.species,bluetooth,r.channel)+",\"stats\":"+statsJson(r.addr,id,r.rssi,bluetooth,r.auth,r.randomAddr,r.first,r.species)+
    ",\"spName\":"+json(SPECIES[r.species<SPECIES_COUNT?r.species:SP_BLIP].name)+",\"rarity\":"+String(SPECIES[r.species<SPECIES_COUNT?r.species:SP_BLIP].rarity);
  if(bluetooth) { out+=",\"appearance\":"+String(r.appearance)+",\"tx\":"+String(r.txPower); const char* c=companyName(r.company); if(c) out+=",\"companyName\":"+json(c); const char* sl=serviceLabel(r.service16?r.service16:r.serviceData16); if(sl) out+=",\"serviceName\":"+json(sl); }
  if(bluetooth) {
    int slot=favoriteSlot(r.addr);
    out+=",\"service\":"+json(r.service)+",\"kind\":"+json(serviceName(r.service16))+",\"company\":"+String(r.company)+",\"favorite\":"+json(slot>=0?favorites[slot].label:"");
  } else out+=",\"channel\":"+String(r.channel)+",\"auth\":"+String(r.auth);
  return out+"}";
}
String observationsJson() {
  String out="{\"wifi\":["; out.reserve(24576);
  for(int i=0;i<wifiCount;i++) { if(i) out+=','; out+=radioJson(wifiRows[i],false); }
  out+="],\"ble\":[";
  int count; portENTER_CRITICAL(&bleLock); count=bleCount; portEXIT_CRITICAL(&bleLock);
  for(int i=0;i<count;i++) { Radio r; portENTER_CRITICAL(&bleLock); r=bleRows[i]; portEXIT_CRITICAL(&bleLock); if(i) out+=','; out+=radioJson(r,true); }
  return out+"]}";
}
bool snapshot(const String& label,const String& time="") {
  String record="{\"session\":"+json(bootSession)+",\"uptime\":"+String(millis())+",\"time\":"+json(time)+",\"label\":"+json(label)+",\"observations\":"+observationsJson()+"}";
  return appendJournal(record);
}
void gapEvent(esp_gap_ble_cb_event_t event,esp_ble_gap_cb_param_t* p) {
  if(event==ESP_GAP_BLE_SCAN_PARAM_SET_COMPLETE_EVT) {
    if(bleWanted && p->scan_param_cmpl.status==ESP_BT_STATUS_SUCCESS) esp_ble_gap_start_scanning(mode==WORLD?12:5);
    else bleDone=true;
  }
  if(event==ESP_GAP_BLE_SCAN_START_COMPLETE_EVT) {
    bleScanRunning=p->scan_start_cmpl.status==ESP_BT_STATUS_SUCCESS;
    if(!bleScanRunning) bleDone=true;
    else if(!bleWanted) esp_ble_gap_stop_scanning();
  }
  if(event==ESP_GAP_BLE_SCAN_STOP_COMPLETE_EVT) bleScanRunning=false;
  if(event!=ESP_GAP_BLE_SCAN_RESULT_EVT) return;
  auto &r=p->scan_rst;
  if(r.search_evt==ESP_GAP_SEARCH_INQ_CMPL_EVT) { bleScanRunning=false; bleDone=true; return; }
  if(r.search_evt!=ESP_GAP_SEARCH_INQ_RES_EVT) return;
  Radio row;
  snprintf(row.addr,sizeof(row.addr),"%02X:%02X:%02X:%02X:%02X:%02X",r.bda[0],r.bda[1],r.bda[2],r.bda[3],r.bda[4],r.bda[5]);
  recordBlePacket(r.bda,r.rssi,r.ble_evt_type,r.ble_adv,r.adv_data_len);
  AdvertisementInfo info=parseAdvertisement(r.ble_adv,r.adv_data_len+r.scan_rsp_len);
  strlcpy(row.name,info.name[0]?info.name:"(unnamed)",sizeof(row.name));
  strlcpy(row.service,info.service,sizeof(row.service)); row.company=info.company; row.service16=info.service16;
  row.randomAddr=r.ble_addr_type==BLE_ADDR_TYPE_RANDOM||r.ble_addr_type==BLE_ADDR_TYPE_RPA_RANDOM;
  uint32_t now=millis();
  portENTER_CRITICAL(&bleLock);
  int index=-1; for(int i=0;i<bleCount;i++) if(!strcmp(bleRows[i].addr,row.addr)) { index=i; break; }
  if(index<0 && bleCount<64) index=bleCount++;
  if(index<0) { index=0; for(int i=1;i<64;i++) if(uint32_t(now-bleRows[i].seen)>uint32_t(now-bleRows[index].seen)) index=i; }
  auto &stored=bleRows[index];
  if(strcmp(stored.addr,row.addr)) stored=row;
  else {
    if(info.name[0]) strlcpy(stored.name,info.name,sizeof(stored.name));
    if(info.service[0]) { strlcpy(stored.service,info.service,sizeof(stored.service)); stored.service16=info.service16; }
    if(info.company>=0) stored.company=info.company;
  }
  // Merge clues across advertisements and scan responses, then classify.
  if(info.vendorType>=0) stored.vendorType=info.vendorType;
  if(info.appearance>=0) stored.appearance=info.appearance;
  if(info.txPower!=127) stored.txPower=info.txPower;
  if(info.serviceData16) stored.serviceData16=info.serviceData16;
  {
    AdvertisementInfo merged; merged.company=stored.company; merged.service16=stored.service16; merged.vendorType=stored.vendorType;
    merged.appearance=stored.appearance; merged.serviceData16=stored.serviceData16;
    uint8_t next=classifyBle(merged,strcmp(stored.name,"(unnamed)")?stored.name:"",stored.randomAddr);
    if((next!=SP_WISP && next!=SP_BLIP) || stored.species==SP_WISP || stored.species==SP_BLIP || !stored.first) stored.species=next;
  }
  historySample(stored,r.rssi,now);
  portEXIT_CRITICAL(&bleLock);
}
void bleInitWorker(void*) {
  // Initialize on the controller's CPU instead of its small cross-core IPC
  // stack. This avoids the ESP32-S3 IPC stack-canary failure on cold starts.
  BLEDevice::init("Pocket Travel Remote");
  bool ready=esp_bluedroid_get_status()==ESP_BLUEDROID_STATUS_ENABLED;
  if(ready) BLEDevice::setCustomGapHandler(gapEvent);
  bleReady=ready; bleInitComplete=true;
  Serial.printf("BLE init ready=%d core=%d stack-free=%u\n",ready,xPortGetCoreID(),(unsigned)uxTaskGetStackHighWaterMark(nullptr));
  vTaskDelete(nullptr);
}
bool initBLE() {
  if(bleReady) return true;
  if(!bleInitStarted.exchange(true)) {
    if(xTaskCreatePinnedToCore(bleInitWorker,"ble-init",8192,nullptr,2,nullptr,0)!=pdPASS) { bleInitStarted=false; return false; }
  }
  uint32_t at=millis();
  while(!bleInitComplete && uint32_t(millis()-at)<6000) delay(1);
  return bleReady;
}
#include "phone_remote.h"

void scanBLE() {
  if(!initBLE()) { message="BLE init failed"; nextBleScan=millis()+10000; return; }
  esp_ble_scan_params_t p={}; p.scan_type=(mode==WORLD&&worldSettings.bleActive)?BLE_SCAN_TYPE_ACTIVE:BLE_SCAN_TYPE_PASSIVE; p.own_addr_type=BLE_ADDR_TYPE_PUBLIC;
  // Radio World listens harder: a 90% window, sharing the radio with Wi-Fi.
  p.scan_filter_policy=BLE_SCAN_FILTER_ALLOW_ALL; p.scan_interval=0x100; p.scan_window=mode==WORLD?0xE0:0x80; p.scan_duplicate=BLE_SCAN_DUPLICATE_DISABLE;
  bleDone=false; bleWanted=true; bleBusy=true;
  if(esp_ble_gap_set_scan_params(&p)!=ESP_OK) { bleBusy=false; message="BLE scan failed"; nextBleScan=millis()+10000; }
}
void worldLeave();
void changeMode(Mode next) {
  if(mode==WORLD && next!=WORLD) worldLeave();
  setPacketCapture(false);
  stopIR();
  stopRemote();
  clearDiagnostic();
  bleWanted=false;
  if(bleReady && bleScanRunning) esp_ble_gap_stop_scanning();
  bleBusy=false;
  if(wifiBusy) { esp_wifi_scan_stop(); WiFi.scanDelete(); wifiBusy=false; }
  if(nat) WiFi.AP.enableNAPT(false);
  nat=false; WiFi.setAutoReconnect(false); WiFi.disconnect(false,false);
  mode=next; cursor=0; nextScan=millis()+250; nextBleScan=millis()+400; message="Ready";
  worldHunting=false;
  if(mode==WORLD) { setPacketCapture(true); worldBluetooth=false; worldPhaseAt=millis(); wifiFocus=""; wifiFocusChannel=0; message=worldSettings.together?"World: both radios":"World: Wi-Fi sweep"; }
  if(mode==ROUTER) {
    cursor=activeProfile;
    auto &profile=profiles[activeProfile]; uplink=profile.ssid;
    if(profile.used) { WiFi.setAutoReconnect(true); WiFi.begin(profile.ssid,profile.password); message="Connecting "+String(profile.name); }
    else message="Save a Wi-Fi profile";
  }
  if(mode==REMOTE) message=startRemote()?"Pair from your phone":"BLE init failed";
  Serial.printf("MODE %s\n",modeName().c_str());
}
bool number(const String& key,uint32_t maxVal,uint32_t& out) {
  String s=web.arg(key); if(!s.length() || s.length()>10) return false;
  char* end=nullptr; out=strtoul(s.c_str(),&end,10);
  return end && *end==0 && s[0]!='-' && out<=maxVal;
}
bool authorized() {
  if(web.header("X-Token")==token) return true;
  web.send(403,"text/plain","Reload the dashboard"); return false;
}
#include "board_world.h"
void bootSplash() {
  using namespace neon;
  for(int f=0;f<26;f++) {
    lcd.clear(BG); float t=f/25.f;
    for(int y=64;y<128;y+=5+(y-64)/6) lcd.rect(0,y,128,1,GRID_HI);
    for(int x=-96;x<=224;x+=24) lcd.line(64+(x-64)/5,64,x,127,GRID);
    lcd.oval(64,52,22,22,0x5005); lcd.oval(64,52,18,18,0x8009); for(int y=34;y<70;y+=4) lcd.rect(40,y,48,1,BG);
    int w=lcd.textWidth("POCKET",2), dx=f<20&&(f%5==2)?3:0;
    lcd.text(64-w/2+1+dx,22,"POCKET",CYAN,2); lcd.text(64-w/2-1-dx,22,"POCKET",PINK,2); lcd.text(64-w/2,22,"POCKET",0xFFFF,2);
    lcd.centered(42,"// EXPLORER //",HOTPINK); if(t>.4f) lcd.centered(100,"RADIO WORLD 2.0",YELLOW);
    lcd.rect(24,114,80,3,0x1004); lcd.rect(24,114,(int)(80*t),3,CYAN);
    lcd.scanlines(); if(f%6==1) lcd.glitch(f*11);
    lcd.show(); delay(28);
  }
}
void status() {
  Diagnostic d=readDiagnostic();
  String out="{\"worldView\":"+String((int)worldView)+",\"hunting\":"+(worldHunting?"true":"false")+",\"worldSelection\":"+json(worldSharedKey)+",\"worldSelectionRevision\":"+String(worldSelectionRevision)+",\"version\":3,\"session\":"+json(bootSession)+",\"uptime\":"+String(millis())+",\"mode\":"+json(modeName())+",\"message\":"+json(message)+",\"ap\":"+json(apName)+
    ",\"ip\":"+json(localAddress.toString())+",\"clients\":"+String(WiFi.softAPgetStationNum())+",\"uplink\":"+json(WiFi.status()==WL_CONNECTED?WiFi.localIP().toString():"disconnected")+
    ",\"nat\":"+(nat?"true":"false")+",\"rotation\":"+String(orientation.pose.rotation*90)+",\"imuReady\":"+(orientation.healthy()?"true":"false")+",\"heap\":"+String(ESP.getFreeHeap())+
    ",\"irRunning\":"+(irRun?"true":"false")+",\"irSent\":"+String(irSent)+",\"wifiFocus\":"+json(wifiFocus)+",\"bleFocus\":"+json(bleFocus)+
    ",\"wifiAge\":"+String(wifiScanAt?(millis()-wifiScanAt)/1000:0)+",\"wifiBusy\":"+(wifiBusy?"true":"false")+",\"bleBusy\":"+(bleBusy?"true":"false")+
    ",\"remoteConnected\":"+(remoteConnected?"true":"false")+",\"remotePaired\":"+(remoteAuthenticated?"true":"false")+",\"connection\":"+json(connectionName(d.state))+" ,\"observations\":"+observationsJson()+"}";
  web.sendHeader("Cache-Control","no-store"); web.send(200,"application/json",out);
}

#include "travel_routes.h"
#include "packet_routes.h"
#include "page.h"
#include "world.h"
void setupWeb() {
  web.addMiddleware([](WebServer& server,Middleware::Callback next) {
    IPAddress destination=server.client().localIP(), peer=server.client().remoteIP();
    uint32_t mask=(uint32_t)IPAddress(255,255,255,0);
    bool hotspot=destination==localAddress && (((uint32_t)peer&mask)==((uint32_t)localAddress&mask));
    bool loopback=destination==IPAddress(127,0,0,1) && peer==IPAddress(127,0,0,1);
    if(!hotspot && !loopback) { server.send(403,"text/plain","Use the Pocket hotspot to access this dashboard"); return true; }
    server.sendHeader("Cache-Control","no-store"); return next();
  });
  const char* headers[]={"X-Token"}; web.collectHeaders(headers,1);
  web.on("/",HTTP_GET,[]{ String html=FPSTR(PAGE); html.replace("__TOKEN__",token); web.sendHeader("Cache-Control","no-store"); web.send(200,"text/html",html); });
  web.on("/world",HTTP_GET,[]{ const char* marker=strstr(WORLD_PAGE,"__TOKEN__");size_t prefix=marker-WORLD_PAGE;web.setContentLength(strlen(WORLD_PAGE)-9+token.length());web.send(200,"text/html","");web.sendContent_P(WORLD_PAGE,prefix);web.sendContent(token);web.sendContent_P(marker+9); });
  web.on("/api/status",HTTP_GET,status);
  web.on("/api/mode",HTTP_POST,[]{ if(!authorized()) return; uint32_t m; if(!number("mode",9,m)) { web.send(400,"text/plain","Invalid mode"); return; } changeMode((Mode)m); web.send(200,"text/plain","Mode changed"); });
  setupTravelRoutes();
  setupPacketRoutes();
  web.on("/api/world/select",HTTP_POST,[]{
    if(!authorized())return;String key=web.arg("key");collectBoardWorld();int found=-1;
    for(int i=0;i<boardCount;i++)if(key==String(boardRows[i].ble?"ble:":"wifi:")+boardRows[i].address){found=i;break;}
    if(found<0){web.send(409,"text/plain","Signal drifted away; choose a current inhabitant");return;}
    if(mode!=WORLD)changeMode(WORLD);boardSelectFromPhone(found);publishBoardSelection();nextDraw=0;
    web.send(200,"application/json",String("{\"revision\":")+worldSelectionRevision+"}");
  });
  web.on("/api/dex",HTTP_GET,[]{ web.send(200,"application/json",dexJson()); });
  web.on("/api/world/settings",HTTP_GET,[]{ web.send(200,"application/json",String("{\"sweep\":")+worldSettings.sweep+",\"bleActive\":"+(worldSettings.bleActive?"true":"false")+",\"together\":"+(worldSettings.together?"true":"false")+"}"); });
  web.on("/api/world/settings",HTTP_POST,[]{
    if(!authorized()) return; uint32_t v;
    if(web.hasArg("sweep")){ if(!number("sweep",2,v)){ web.send(400,"text/plain","sweep: 0-2"); return; } worldSettings.sweep=v; }
    if(web.hasArg("bleActive")) worldSettings.bleActive=web.arg("bleActive")=="1";
    bool restart=false; if(web.hasArg("together")){ bool t=web.arg("together")=="1"; restart=t!=worldSettings.together; worldSettings.together=t; }
    saveWorldSettings(); if(restart&&mode==WORLD) changeMode(WORLD);
    web.send(200,"text/plain","World settings saved");
  });
  web.on("/api/world/view",HTTP_POST,[]{
    if(!authorized()) return; uint32_t v; if(!number("view",5,v)){ web.send(400,"text/plain","view: 0-5"); return; }
    if(mode!=WORLD) changeMode(WORLD); collectBoardWorld(); enterView((WorldView)v,boardIndex()); nextDraw=0; web.send(200,"text/plain","Board view changed");
  });
  web.on("/api/ir",HTTP_POST,[]{
    if(!authorized()) return;
    uint32_t a,start,end;
    bool extended=web.arg("extended")=="1";
    if(!number("address",extended?65535:255,a)||!number("start",255,start)||!number("end",255,end)||end<start) { web.send(400,"text/plain","Invalid NEC address or command range"); return; }
    if(!irOK) { web.send(503,"text/plain","IR hardware initialization failed"); return; }
    changeMode(INFRARED); irAddress=a; irExtended=extended; irCode=start; irEnd=end; irSent=0; irRun=true; irNext=millis();
    web.send(200,"text/plain","IR sequence started; any button stops it");
  });
  web.on("/api/stop",HTTP_POST,[]{ if(!authorized()) return; stopIR(); web.send(200,"text/plain","Stopped"); });
  web.on("/api/raw",HTTP_POST,[]{
    if(!authorized()) return;
    if(!irOK || irRun) { web.send(409,"text/plain","Stop the sequence first; IR must be ready"); return; }
    String s=web.arg("pulses"); if(!s.length()||s.length()>1600) { web.send(400,"text/plain","Expected 2-256 pulse durations"); return; }
    uint32_t hz; if(!number("khz",56,hz)||hz<30) { web.send(400,"text/plain","Carrier: 30-56 kHz"); return; }
    uint16_t values[256]; int n=0; const char* p=s.c_str(); uint32_t total=0;
    while(*p && n<256) {
      while(*p==' '||*p==','||*p=='\n'||*p=='\r') p++;
      if(!*p) break;
      if(*p<'0'||*p>'9') break;
      char* end; unsigned long v=strtoul(p,&end,10);
      if(end==p || v<1 || v>15000) break;
      values[n++]=v; total+=v; p=end;
    }
    while(*p==' '||*p==','||*p=='\n'||*p=='\r') p++;
    if(*p || n<2 || n%2 || total>150000) { web.send(400,"text/plain","Use an even number of durations, 1-15000 us each, total at most 150000 us"); return; }
    changeMode(INFRARED);
    for(int i=0;i<n/2;i++) { pulses[i]={}; pulses[i].level0=1; pulses[i].duration0=values[2*i]; pulses[i].duration1=values[2*i+1]; }
    rmtSetCarrier(9,true,true,hz*1000,0.33f);
    bool ok=rmtWrite(9,pulses,n/2,200); rmtSetCarrier(9,true,true,38000,0.33f);
    message=ok?"Raw IR sent":"IR send failed"; web.send(ok?200:503,"text/plain",message);
  });
  web.onNotFound([]{ web.send(404,"text/plain","Not found"); }); web.begin();
}
void draw() {
  if(mode==WORLD) { drawBoardWorld(); return; }
  using namespace neon;
  lcd.clear(BG); for(int y=18;y<116;y+=8) lcd.rect(0,y,128,1,0x1004);
  lcd.rect(0,0,128,15,PANEL); lcd.rect(0,15,128,1,PINK); lcd.rect(0,16,46,1,CYAN);
  lcd.text(3,4,"POCKET",CYAN); lcd.text(4,4,"POCKET",CYAN); lcd.text(41,4,"//",PINK); lcd.text(55,4,"EXPLORER",HOTPINK);
  lcd.text(3,20,String(">")+modeName(),YELLOW);
  if(mode==HOME) {
    int start=selection<5?0:selection-4;
    for(int row=0;row<5 && row+start<MENU_COUNT;row++) { int i=row+start; int y=33+row*14;
      if(i==selection) { lcd.rect(0,y,128,13,0x3009); lcd.rect(0,y,2,13,CYAN); lcd.rect(126,y,2,13,PINK); lcd.brackets(3,y+1,122,11,DIMCYAN,3); }
      lcd.text(7,y+3,String(i==selection?"> ":"  ")+labels[i],i==selection?0xFFFF:MUTED); }
    // tiny scroll pips
    for(int i=0;i<MENU_COUNT;i++) lcd.rect(124,34+i*8,2,5,i==selection?PINK:DIM);
  } else if(mode==WIFI_SCAN || mode==BLE_SCAN) {
    int n=wifiCount; if(mode==BLE_SCAN) { portENTER_CRITICAL(&bleLock); n=bleCount; portEXIT_CRITICAL(&bleLock); }
    lcd.text(3,33,String(n)+" seen "+((wifiBusy||bleBusy)?"scanning":""),neon::GREEN);
    if(n) {
      cursor=(cursor%n+n)%n;
      Radio r;
      if(mode==BLE_SCAN) { portENTER_CRITICAL(&bleLock); r=bleRows[cursor]; portEXIT_CRITICAL(&bleLock); } else r=wifiRows[cursor];
      lcd.text(3,48,String(r.name).substring(0,20)); lcd.text(3,62,r.addr,0xBDF7);
      lcd.text(3,76,String(r.rssi)+" dBm"+(mode==WIFI_SCAN?" ch "+String(r.channel):""));
      int width=constrain((r.rssi+100)*2,0,120); for(int s2=0;s2<width;s2+=3) lcd.rect(3+s2,89,2,6,s2<40?neon::CYAN:s2<80?neon::PINK:neon::YELLOW);
      bool focused=(mode==WIFI_SCAN?wifiFocus:bleFocus)==r.addr;
      if(focused) {
        lcd.rect(0,97,128,17,0x0841);
        for(int j=0;j<r.historyCount;j++) { int h=constrain((int)r.history[(r.historyHead+16-r.historyCount+j)%16]+100,0,60)/4; lcd.rect(3+j*7,113-h,5,h,0x07FF); }
        if(uint32_t(millis()-r.seen)>8000) lcd.text(3,99,"Signal stale",0xFFE0);
      } else lcd.text(3,101,mode==BLE_SCAN?String(serviceName(r.service16)).substring(0,12)+" OK:find":String(cursor+1)+" / "+String(n)+"  OK:focus");
    } else lcd.text(3,60,"Listening...");
  } else if(mode==INFRARED) {
    lcd.text(3,38,"NEC address "+String(irAddress));
    lcd.text(3,54,"Code "+String(irCode)); lcd.text(3,70,"Sent "+String(irSent),0x07E0);
    lcd.text(3,88,irRun?"ANY BUTTON = STOP":"OK sends command");
    lcd.text(3,102,message.substring(0,20));
  } else if(mode==ROUTER) {
    Diagnostic d=readDiagnostic();
    lcd.text(3,36,profiles[cursor].used?profiles[cursor].name:"(empty profile)");
    lcd.text(3,50,String(cursor+1)+"/8 OK:connect");
    lcd.text(3,66,connectionName(d.state),d.state==ConnectionState::Online?0x07E0:0xFFE0);
    lcd.text(3,81,nat?"Sharing on":"Sharing off");
    lcd.text(3,97,localAddress.toString());
  } else if(mode==REMOTE) {
    lcd.text(3,38,remoteAuthenticated?"Phone paired":"Pair Pocket Remote");
    lcd.text(3,55,remoteActions[remoteSelection],0x07FF);
    lcd.text(3,75,"OK: send control"); lcd.text(3,94,message.substring(0,20));
  } else if(mode==JOURNAL) {
    lcd.text(3,38,storageReady?"Journal ready":"Storage unavailable");
    lcd.text(3,56,"OK: save snapshot"); lcd.text(3,76,"Label / export on"); lcd.text(3,90,"phone dashboard");
    lcd.text(3,104,message.substring(0,20));
  } else if(mode==NOTES) {
    lcd.text(3,38,"Offline trip notes"); lcd.text(3,56,"Read / edit on phone");
    lcd.text(3,76,localAddress.toString()); lcd.text(3,94,"Works without uplink");
  } else {
    lcd.text(3,35,apName); lcd.text(3,49,"Key: "+apPass);
    lcd.text(3,64,localAddress.toString()); lcd.text(3,79,"RAM "+String(ESP.getFreeHeap()/1024)+" KB");
    lcd.text(3,94,"PSRAM "+String(ESP.getPsramSize()/1024)+" KB");
    lcd.text(3,105,String(irOK?"IR OK":"IR ERR")+(orientation.healthy()?" IMU OK":" IMU ERR"));
  }
  lcd.rect(0,116,128,12,PANEL); lcd.rect(0,116,128,1,DIMPINK); lcd.rect(90,116,38,1,CYAN);
  lcd.text(2,119,mode==HOME?"UP   SELECT   DOWN":"Hold OK: back",MUTED);
  lcd.scanlines(); lcd.glitch(millis());
  lcd.show();
}
struct Button { int pin; bool raw=false,down=false,held=false,suppress=false; uint32_t edge=0,at=0,repeatAt=0; };
Button buttons[]={{0},{47},{48}};
void sharedSelectionSelfTest(void* arg){
 String key=*(String*)arg;delete (String*)arg;bool passed=true;
 for(int step=0;step<2;step++){
  WiFiClient client;client.setTimeout(3000);String body="key="+key,reply;
  if(client.connect(IPAddress(127,0,0,1),80)){
   String request=String(step?"GET /api/status":"POST /api/world/select")+" HTTP/1.0\r\nHost: localhost\r\nX-Token: "+token+"\r\nContent-Type: application/x-www-form-urlencoded\r\nContent-Length: "+String(step?0:body.length())+"\r\n\r\n"+(step?String(""):body);
   client.print(request);reply=client.readString();client.stop();
  }
  bool ok=reply.startsWith("HTTP/1.1 200")||reply.startsWith("HTTP/1.0 200");if(step)ok=ok&&reply.indexOf("\"worldSelection\":"+json(key))>=0;passed&=ok;
 }
 Serial.printf("SHARED HTTP %s key=%s\n",passed?"PASS":"FAIL",key.c_str());vTaskDelete(nullptr);
}
volatile bool httpTesting=false;
void httpSelfTest(void*) {
  struct Check { const char* method; const char* path; const char* body; int expected; bool auth; };
  WorldPing initialPing;portENTER_CRITICAL(&worldPingLock);initialPing=worldPing;portEXIT_CRITICAL(&worldPingLock);
  int pingExpected=(!initialPing.busy&&(!initialPing.started||uint32_t(millis()-initialPing.started)>=10000))?202:429;
  const Check checks[]={
    {"POST","/api/ping","ip=127.0.0.1",pingExpected,true}, {"POST","/api/ping","ip=127.0.0.1",429,true},
    {"GET","/","",200,false}, {"GET","/world","",200,false}, {"GET","/api/status","",200,false}, {"GET","/api/radio","",200,false},
    {"POST","/api/listen","kind=wifi&address=invalid",400,true}, {"POST","/api/listen","op=clear",403,false},
    {"POST","/api/ping","ip=8.8.8.8",400,true}, {"POST","/api/ping","ip=127.0.0.1",403,false},
    {"POST","/api/mode","mode=0",403,false}, {"POST","/api/mode","mode=10",400,true},
    {"POST","/api/ir","address=0&start=3&end=2",400,true},
    {"POST","/api/raw","khz=38&pulses=9000,4500,560",400,true},
    {"GET","/api/config","",200,false}, {"GET","/api/network","",200,false},
    {"GET","/api/notes","",storageReady?200:503,false}, {"GET","/notes","",200,false},
    {"GET","/api/journal","",storageReady?200:503,false},
    {"POST","/api/notes","text=should-not-save",403,false},
    {"POST","/api/profiles","slot=8&op=save",400,true},
    {"POST","/api/profiles","slot=0&op=save&name=Test&ssid=Test&password=short",400,true},
    {"POST","/api/favorites","slot=0&label=Test&address=invalid",400,true},
    {"POST","/api/focus","kind=invalid&address=",400,true},
    {"POST","/api/remote","action=99",400,true},
    {"POST","/api/country","country=INVALID",400,true},
    {"POST","/api/world/select","key=wifi:invalid",409,true},
    {"POST","/api/world/select","key=wifi:invalid",403,false},
    {"GET","/missing","",404,false}
  };
  int passed=0;
  for(auto &c:checks) {
    WiFiClient client; client.setTimeout(3000);
    int code=0;
    if(client.connect(IPAddress(127,0,0,1),80)) {
      String request=String(c.method)+" "+c.path+" HTTP/1.0\r\nHost: localhost\r\n";
      if(c.auth) request+="X-Token: "+token+"\r\n";
      request+="Content-Type: application/x-www-form-urlencoded\r\nContent-Length: "+String(strlen(c.body))+"\r\n\r\n"+c.body;
      client.print(request);
      String first=client.readStringUntil('\n'); code=first.substring(9,12).toInt();
      // Drain the response so the web server can finish before the next check.
      uint32_t start=millis();
      while((client.connected()||client.available()) && millis()-start<3000) { while(client.available()) client.read(); vTaskDelay(1); }
    }
    client.stop();
    if(code==c.expected) passed++;
    Serial.printf("HTTP TEST %s %s status=%d expected=%d\n",c.method,c.path,code,c.expected);
  }
  Serial.printf("HTTP TEST RESULT %d/%u passed (device loopback only)\n",passed,(unsigned)(sizeof(checks)/sizeof(checks[0])));
  httpTesting=false; vTaskDelete(nullptr);
}
void action(int b,bool held) {
  b=navigationButton(b,orientation.pose.rotation);
  if(irRun) { stopIR(); return; }
  if(held) { if(mode==WORLD) boardWorldHold(b); else if(b==1) changeMode(HOME); return; }
  if(mode==HOME) { if(b==1) changeMode((Mode)(selection+1)); else selection=(selection+(b==0?MENU_COUNT-1:1))%MENU_COUNT; }
  else if(mode==WIFI_SCAN || mode==BLE_SCAN) {
    if(b==1) {
      int n=wifiCount; if(mode==BLE_SCAN) { portENTER_CRITICAL(&bleLock); n=bleCount; portEXIT_CRITICAL(&bleLock); }
      if(n) {
        int index=(cursor%n+n)%n; Radio r;
        if(mode==BLE_SCAN) { portENTER_CRITICAL(&bleLock); r=bleRows[index]; portEXIT_CRITICAL(&bleLock); } else r=wifiRows[index];
        String &focus=mode==WIFI_SCAN?wifiFocus:bleFocus;
        focus=focus==r.addr?"":r.addr;
        if(mode==WIFI_SCAN) wifiFocusChannel=focus.length()?r.channel:0;
      }
      nextScan=0;
    } else cursor+=(b==0?-1:1);
  }
  else if(mode==WORLD) boardWorldButton(b);
  else if(mode==ROUTER) { if(b==1) { activeProfile=cursor; prefs.putUChar("profile",activeProfile); changeMode(ROUTER); cursor=activeProfile; } else cursor=(cursor+(b==0?7:1))%8; }
  else if(mode==REMOTE) { if(b==1) message=sendRemote(remoteSelection)?"Control sent":"Pair phone first"; else remoteSelection=(remoteSelection+(b==0?5:1))%6; }
  else if(mode==JOURNAL && b==1) message=snapshot("Device snapshot")?"Snapshot saved":"Save failed";
  else if(mode==INFRARED) {
    if(b==1) { bool ok=transmitNEC(irAddress,irCode,irExtended); message=ok?"IR command sent":"IR send failed"; if(ok) irSent++; }
    else irCode=(irCode+(b==0?255:1))%256;
  }
}
void pollButtons() {
  for(int i=0;i<3;i++) {
    auto &b=buttons[i]; bool down=digitalRead(b.pin)==LOW;
    if(down!=b.raw) { b.raw=down; b.edge=millis(); if(down && irRun) { stopIR(); b.suppress=true; } }
    if(millis()-b.edge>=30 && b.down!=b.raw) {
      b.down=b.raw;
      if(b.down) { b.at=millis(); b.held=b.suppress; }
      else { if(!b.held) action(i,false); b.suppress=false; }
    }
    if(b.down && !b.held && millis()-b.at>=700) { b.held=true; b.repeatAt=millis(); action(i,true); }
    // Outer buttons repeat while held in Radio World (zoom, fast browse).
    else if(b.down && b.held && !b.suppress && i!=1 && mode==WORLD && millis()-b.repeatAt>=220) { b.repeatAt=millis(); action(i,true); }
  }
}
void setup() {
  Serial.begin(115200); prefs.begin("pocket",false);
  for(auto &b:buttons) pinMode(b.pin,INPUT_PULLUP);
  lcd.begin();
  orientation.pose.rotation=2; lcd.setRotation(2); // upright until the motion sensor says otherwise
  bootSplash();
  orientation.begin();
  beginStorage();
  apPass=prefs.getString("apkey",""); if(apPass.length()<12) { char k[13]; snprintf(k,sizeof(k),"%012llX",(unsigned long long)esp_random()<<16 | (esp_random()&0xffff)); apPass=k; prefs.putString("apkey",apPass); }
  token=String(esp_random(),HEX)+String(esp_random(),HEX);
  apName="Pocket-"+String((uint32_t)ESP.getEfuseMac()&0xffff,HEX);
  WiFi.persistent(false); WiFi.mode(WIFI_AP_STA); WiFi.setAutoReconnect(true);
  countryCode=prefs.getString("country","US");
  esp_wifi_set_country_code(countryCode.c_str(),true);
  apOK=configureHotspot(localAddress);
  irOK=rmtInit(9,RMT_TX_MODE,RMT_MEM_NUM_BLOCKS_1,1000000) && rmtSetCarrier(9,true,true,38000,0.33f);
  loadWorldSettings(); loadDex();
  setupWeb(); message=apOK?"Ready":"Hotspot failed";
  Serial.printf("POCKET READY ap=%s ip=%s heap=%u psram=%u IR=%d\n",apName.c_str(),WiFi.softAPIP().toString().c_str(),ESP.getFreeHeap(),ESP.getPsramSize(),irOK);
  draw();
}
void loop() {
  pollButtons();
  bool buttonDown=false;
  for(auto &b:buttons) buttonDown|=b.raw || b.down;
  if(orientation.poll(buttonDown)) {
    lcd.setRotation(orientation.pose.rotation); nextDraw=0;
    Serial.printf("SCREEN rotation=%d; outer buttons %s\n",orientation.pose.rotation*90,outerSwapped(orientation.pose.rotation)?"swapped":"normal");
  }
  dexMaintain();
  updateExposure();web.handleClient(); dnsRelay.poll(); pollRemote();
  // Radio World either runs both radios at once (coexistence time-slices the
  // antenna) or alternates short Wi-Fi and BLE phases.
  if(mode==WORLD && !worldSettings.together && uint32_t(millis()-worldPhaseAt)>=(worldBluetooth?6000u:7000u)) {
    if(wifiBusy) { esp_wifi_scan_stop(); WiFi.scanDelete(); wifiBusy=false; }
    bleWanted=false;
    if(bleReady && bleScanRunning) esp_ble_gap_stop_scanning();
    bleBusy=false; bleDone=false;
    worldBluetooth=!worldBluetooth; setPacketCapture(!worldBluetooth); worldPhaseAt=millis(); nextScan=nextBleScan=millis()+150;
    message=worldBluetooth?"World: BLE listening":"World: Wi-Fi sweep";
  }
  bool worldWifi=mode==WORLD && (worldSettings.together || !worldBluetooth), worldBle=mode==WORLD && (worldSettings.together || worldBluetooth);
  if(mode==WIFI_SCAN || worldWifi) {
    if(!wifiBusy && (int32_t)(millis()-nextScan)>=0) {
      bool passive=mode!=WORLD || worldSettings.sweep<2;
      uint32_t dwell=mode==WORLD?SWEEP_DWELL_MS[worldSettings.sweep%3]:300;
      if(mode==WORLD && wifiFocusChannel) dwell=max<uint32_t>(dwell,160);
      WiFi.scanDelete(); int result=WiFi.scanNetworks(true,true,passive,dwell,wifiFocusChannel);
      wifiBusy=result==WIFI_SCAN_RUNNING; nextScan=millis()+12000;
      if(!wifiBusy) message="Wi-Fi scan failed";
    }
    if(wifiBusy) {
      int n=WiFi.scanComplete();
      if(n>=0) {
        int previousCount=wifiCount; memcpy(wifiPrevious,wifiRows,sizeof(wifiRows));
        uint32_t now=millis(); wifiScanAt=now;
        // A channel-focused sweep only sees one channel: keep the others alive.
        int kept=0;
        if(wifiFocusChannel) for(int j=0;j<previousCount && kept<48;j++) if(wifiPrevious[j].channel!=wifiFocusChannel && uint32_t(now-wifiPrevious[j].seen)<60000) wifiRows[kept++]=wifiPrevious[j];
        wifiCount=kept;
        for(int i=0;i<n && wifiCount<48;i++) {
          auto &r=wifiRows[wifiCount]; r=Radio{}; String address=WiFi.BSSIDstr(i);
          bool duplicate=false; for(int k=0;k<wifiCount;k++) if(address==wifiRows[k].addr) duplicate=true;
          if(duplicate) continue;
          for(int j=0;j<previousCount;j++) if(address==wifiPrevious[j].addr) { r=wifiPrevious[j]; break; }
          strlcpy(r.name,WiFi.SSID(i).length()?WiFi.SSID(i).c_str():"(hidden)",sizeof(r.name)); strlcpy(r.addr,address.c_str(),sizeof(r.addr));
          r.channel=WiFi.channel(i); r.auth=WiFi.encryptionType(i); historySample(r,WiFi.RSSI(i),wifiScanAt);
          auto* info=(wifi_ap_record_t*)WiFi.getScanInfoByIndex(i);
          if(info) r.extra=(info->phy_11b?1:0)|(info->phy_11g?2:0)|(info->phy_11n?4:0)|(info->phy_11ax?8:0)|(info->wps?16:0)|(info->second!=WIFI_SECOND_CHAN_NONE?32:0)|((info->bssid[0]&2)?64:0);
          r.species=classifyWifi(r.name,r.auth,r.extra&64);
          wifiCount++;
        }
        // In Radio World, APs missed by one quick sweep linger until their grace period.
        if(mode==WORLD) for(int j=0;j<previousCount && wifiCount<48;j++) {
          bool present=false; for(int k=0;k<wifiCount;k++) if(!strcmp(wifiRows[k].addr,wifiPrevious[j].addr)) { present=true; break; }
          if(!present && uint32_t(now-wifiPrevious[j].seen)<60000) wifiRows[wifiCount++]=wifiPrevious[j];
        }
        WiFi.scanDelete(); wifiBusy=false;
        nextScan=millis()+(mode==WORLD?(wifiFocusChannel?250:1200):(wifiFocus.length()?1500:12000)); message="Wi-Fi scan complete";
      } else if(n!=WIFI_SCAN_RUNNING) { wifiBusy=false; message="Wi-Fi scan failed"; }
    }
  }
  if(mode==BLE_SCAN || worldBle) {
    if(bleDone.exchange(false)) { bleBusy=false; nextBleScan=millis()+(mode==WORLD?100:3000); message="BLE scan complete"; }
    if(!bleBusy && (int32_t)(millis()-nextBleScan)>=0) scanBLE();
  }
  if(mode==ROUTER) {
    bool connected=WiFi.status()==WL_CONNECTED;
    if(connected && !nat && avoidSubnetConflict()) { WiFi.STA.setDefault(); nat=WiFi.AP.enableNAPT(true); message=nat?"Internet sharing on":"NAT enable failed"; }
    if(!connected && nat) { WiFi.AP.enableNAPT(false); nat=false; clearDiagnostic(); message="Uplink disconnected"; }
    if(connected && nat && (int32_t)(millis()-nextDiagnostic)>=0) startDiagnostic();
  }
  if(irRun && (int32_t)(millis()-irNext)>=0) {
    if(transmitNEC(irAddress,irCode,irExtended)) { irSent++; message="IR sequence"; }
    else { stopIR(); message="IR send failed"; }
    if(irCode>=irEnd) { irRun=false; message="Sequence complete"; } else irCode++;
    irNext=millis()+350;
  }
  if((int32_t)(millis()-nextDraw)>=0) { uint32_t started=millis(); draw(); drawMs=millis()-started; nextDraw=started+(mode==WORLD?33:120); }
  if(Serial.available()) {
    char c=Serial.read(); if(c>='0'&&c<='9') changeMode((Mode)(c-'0'));
    if(c=='s') stopIR();
    if(c=='u'&&mode==WORLD){collectBoardWorld();if(boardCount){auto &n=boardRows[(boardIndex()+1)%boardCount];String* key=new String(String(n.ble?"ble:":"wifi:")+n.address);if(xTaskCreate(sharedSelectionSelfTest,"selection-test",6144,key,1,nullptr)!=pdPASS)delete key;}}
    if(c=='w'&&mode==WORLD){drawBoardWorld();lcd.dump();}
    if(mode==WORLD&&(c=='<'||c=='>'||c=='=')){boardWorldButton(c=='<'?0:c=='>'?2:1);Serial.printf("BOARD WORLD selected=%s follow=%d count=%d\n",boardSelected.c_str(),boardFollow,boardCount);}

    if(c=='d') startDiagnostic();
    if(c=='t') storageSelfTest();
    if(c=='p'){Serial.print("PACKETS ");Serial.println(packetsJson());}
    if(c=='f'&&wifiCount){uint8_t mac[6];parsePacketMac(wifiRows[0].addr,mac);portENTER_CRITICAL(&packetLock);packets.focus(false,mac);portEXIT_CRITICAL(&packetLock);wifiFocus=wifiRows[0].addr;wifiFocusChannel=wifiRows[0].channel;Serial.println("PACKET FOCUS Wi-Fi");}
    if(c=='b'&&bleCount){Radio row;portENTER_CRITICAL(&bleLock);row=bleRows[0];portEXIT_CRITICAL(&bleLock);uint8_t mac[6];parsePacketMac(row.addr,mac);portENTER_CRITICAL(&packetLock);packets.focus(true,mac);portEXIT_CRITICAL(&packetLock);Serial.println("PACKET FOCUS BLE");}
    if(c=='c'){portENTER_CRITICAL(&packetLock);packets.focus(false,nullptr);portEXIT_CRITICAL(&packetLock);wifiFocus="";wifiFocusChannel=0;Serial.println("PACKET FOCUS cleared");}
    if(c=='v'){startWorldPing(IPAddress(127,0,0,1));}
    if(c=='j') { Serial.print("DATA "); Serial.println(configJson()); Serial.print("DATA "); Serial.println(observationsJson()); }
    if(c=='k') Serial.printf("HOTSPOT name=%s key=%s ip=%s\n",apName.c_str(),apPass.c_str(),WiFi.softAPIP().toString().c_str());
    if(c=='o') Serial.printf("ORIENTATION imu=%d healthy=%d rotation=%d accel=%.3f,%.3f,%.3f gyro=%.2f,%.2f,%.2f nav=%d,%d,%d\n",orientation.ready,orientation.healthy(),orientation.pose.rotation*90,orientation.ax,orientation.ay,orientation.az,orientation.gx,orientation.gy,orientation.gz,navigationButton(0,orientation.pose.rotation),navigationButton(1,orientation.pose.rotation),navigationButton(2,orientation.pose.rotation));
    if(c=='h' && !httpTesting) { httpTesting=true; if(xTaskCreate(httpSelfTest,"http-test",6144,nullptr,1,nullptr)!=pdPASS) { httpTesting=false; Serial.println("HTTP TEST could not start"); } }
    if(c=='r') Serial.printf("PERF draw=%ums show=%uus heap=%u wifi=%d ble=%d view=%d zoom=%.2f sweep=%d together=%d\n",(unsigned)drawMs,(unsigned)lcd.lastShowUs,ESP.getFreeHeap(),wifiCount,bleCount,(int)worldView,userZoom,worldSettings.sweep,worldSettings.together);
    if(mode==WORLD&&c>='A'&&c<='G'){enterView((WorldView)(c-'A'),boardIndex());Serial.printf("VIEW %d\n",(int)worldView);}
    if(mode==WORLD&&(c=='['||c==']')){boardWorldHold(c=='['?0:2);}
    if(mode==WORLD&&c=='M'){boardWorldHold(1);}
    if(c=='x'){Serial.print("DEX ");Serial.println(dexJson());}
    if(c=='?') Serial.printf("STATUS mode=%s wifi=%d ble=%d clients=%d nat=%d heap=%u minheap=%u psram=%u IR=%d BLE=%d HID=%d\n",modeName().c_str(),wifiCount,bleCount,WiFi.softAPgetStationNum(),nat,ESP.getFreeHeap(),ESP.getMinFreeHeap(),ESP.getPsramSize(),irOK,bleReady.load(),remoteReady);
  }
  delay(3);
}
