#pragma once
#include "packet_logic.h"
#include "esp_wifi_ap_get_sta_list.h"
PacketLedger packets;
portMUX_TYPE packetLock=portMUX_INITIALIZER_UNLOCKED;
std::atomic<bool> wifiCapture{false};uint8_t ownAccessPoint[6]={};
uint32_t wifiObservedMs=0,bleObservedMs=0,exposureAt=0;
void updateExposure(){uint32_t now=millis(),dt=now-exposureAt;exposureAt=now;if(wifiCapture)wifiObservedMs+=dt;if(bleScanRunning)bleObservedMs+=dt;}
String packetMac(const uint8_t* p){char b[18];snprintf(b,sizeof(b),"%02X:%02X:%02X:%02X:%02X:%02X",p[0],p[1],p[2],p[3],p[4],p[5]);return b;}
bool parsePacketMac(const String& s,uint8_t* p){if(s.length()!=17)return false;for(int i=0;i<6;i++){if(i&&s[i*3-1]!=':')return false;char a=s[i*3],b=s[i*3+1];if(!isxdigit((unsigned char)a)||!isxdigit((unsigned char)b))return false;char h[3]={a,b,0};p[i]=strtoul(h,nullptr,16);}return true;}
void packetCallback(void* buf,wifi_promiscuous_pkt_type_t kind){
  if(!wifiCapture||!buf||(kind!=WIFI_PKT_MGMT&&kind!=WIFI_PKT_DATA&&kind!=WIFI_PKT_CTRL))return;
  auto* p=(wifi_promiscuous_pkt_t*)buf;if(p->rx_ctrl.rx_state||p->rx_ctrl.sig_len<4)return;
  FrameInfo f;if(!decodeWifiFrame(p->payload,p->rx_ctrl.sig_len-4,f)||!memcmp(f.mac,ownAccessPoint,6))return;
  uint32_t now=millis();portENTER_CRITICAL(&packetLock);
  // Control frames have no BSSID; associate them only with an already observed AP address.
  if(f.type==1){if(packets.find(false,f.mac)<0){if(!f.alternateValid||packets.find(false,f.alternate)<0){portEXIT_CRITICAL(&packetLock);return;}memcpy(f.mac,f.alternate,6);}}
  packets.record(false,f.mac,now,p->rx_ctrl.rssi,p->rx_ctrl.sig_len,p->rx_ctrl.channel,f.type,f.subtype,f.protectedFrame,f.retry,f.direction);
  portEXIT_CRITICAL(&packetLock);
}
void setPacketCapture(bool on){
  updateExposure();if(on==wifiCapture)return;
  if(on){wifi_promiscuous_filter_t filter={};filter.filter_mask=WIFI_PROMIS_FILTER_MASK_MGMT|WIFI_PROMIS_FILTER_MASK_DATA|WIFI_PROMIS_FILTER_MASK_CTRL;esp_wifi_get_mac(WIFI_IF_AP,ownAccessPoint);
    if(esp_wifi_set_promiscuous_rx_cb(packetCallback)!=ESP_OK||esp_wifi_set_promiscuous_filter(&filter)!=ESP_OK){message="Packet listener unavailable";return;}
    wifi_promiscuous_filter_t control={};control.filter_mask=WIFI_PROMIS_CTRL_FILTER_MASK_ALL;esp_wifi_set_promiscuous_ctrl_filter(&control);
    wifiCapture=esp_wifi_set_promiscuous(true)==ESP_OK;
  }else{wifiCapture=false;esp_wifi_set_promiscuous(false);}
}
void recordBlePacket(const uint8_t* mac,int rssi,uint8_t subtype,const uint8_t* payload,size_t length){portENTER_CRITICAL(&packetLock);packets.record(true,mac,millis(),rssi,length,0,3,subtype,false,false,0,payload,length);portEXIT_CRITICAL(&packetLock);}
struct WorldPing {uint32_t id=0,started=0,done=0,generation=0;int error=0;uint32_t sent=0,received=0;int count=0,replies[3]={-1,-1,-1};char target[16]={};bool busy=false;};
WorldPing worldPing;portMUX_TYPE worldPingLock=portMUX_INITIALIZER_UNLOCKED;
struct WorldPingContext {SemaphoreHandle_t done;int values[3]={-1,-1,-1};};
void worldPingSuccess(esp_ping_handle_t h,void* arg){auto* c=(WorldPingContext*)arg;uint16_t seq=0;uint32_t ms=0;esp_ping_get_profile(h,ESP_PING_PROF_SEQNO,&seq,sizeof(seq));esp_ping_get_profile(h,ESP_PING_PROF_TIMEGAP,&ms,sizeof(ms));if(seq>=1&&seq<=3)c->values[seq-1]=ms;}
void worldPingEnd(esp_ping_handle_t,void* arg){xSemaphoreGive(((WorldPingContext*)arg)->done);}
void worldPingTask(void*){
  WorldPing request;portENTER_CRITICAL(&worldPingLock);request=worldPing;portEXIT_CRITICAL(&worldPingLock);
  IPAddress target;target.fromString(request.target);WorldPingContext context;context.done=xSemaphoreCreateBinary();esp_ping_handle_t handle=nullptr;
  esp_ping_config_t cfg=ESP_PING_DEFAULT_CONFIG();cfg.count=3;cfg.interval_ms=600;cfg.timeout_ms=900;cfg.task_stack_size=3072;
  IP_ADDR4(&cfg.target_addr,target[0],target[1],target[2],target[3]);esp_ping_callbacks_t cb={};cb.cb_args=&context;cb.on_ping_success=worldPingSuccess;cb.on_ping_end=worldPingEnd;
  esp_err_t error=context.done?esp_ping_new_session(&cfg,&cb,&handle):ESP_ERR_NO_MEM;uint32_t sent=0,received=0;if(error==ESP_OK){error=esp_ping_start(handle);if(error==ESP_OK&&xSemaphoreTake(context.done,pdMS_TO_TICKS(5500))!=pdTRUE){error=ESP_ERR_TIMEOUT;esp_ping_stop(handle);xSemaphoreTake(context.done,portMAX_DELAY);} // Keep callback context alive until the stopped SDK session finishes.
  esp_ping_get_profile(handle,ESP_PING_PROF_REQUEST,&sent,sizeof(sent));esp_ping_get_profile(handle,ESP_PING_PROF_REPLY,&received,sizeof(received));esp_ping_stop(handle);esp_ping_delete_session(handle);}if(context.done)vSemaphoreDelete(context.done);
  portENTER_CRITICAL(&worldPingLock);worldPing.error=error;worldPing.sent=sent;worldPing.received=received;worldPing.count=3;for(int i=0;i<3;i++)worldPing.replies[i]=context.values[i];worldPing.busy=false;worldPing.done=millis();portEXIT_CRITICAL(&worldPingLock);vTaskDelete(nullptr);
}
int pingClients(wifi_sta_mac_ip_list_t& ips){wifi_sta_list_t sta={};ips={};if(esp_wifi_ap_get_sta_list(&sta)!=ESP_OK||esp_wifi_ap_get_sta_list_with_ip(&sta,&ips)!=ESP_OK)return 0;return ips.num;}
bool startWorldPing(IPAddress target){
  WorldPing p;portENTER_CRITICAL(&worldPingLock);p=worldPing;portEXIT_CRITICAL(&worldPingLock);if(p.busy||(p.started&&uint32_t(millis()-p.started)<10000))return false;
  p=WorldPing{};p.id=worldPing.id+1;p.busy=true;p.started=millis();p.generation=networkGeneration;strlcpy(p.target,target.toString().c_str(),sizeof(p.target));
  portENTER_CRITICAL(&worldPingLock);worldPing=p;portEXIT_CRITICAL(&worldPingLock);
  if(xTaskCreate(worldPingTask,"world-ping",4096,nullptr,1,nullptr)!=pdPASS){portENTER_CRITICAL(&worldPingLock);worldPing.busy=false;portEXIT_CRITICAL(&worldPingLock);return false;}return true;
}
String pingJson(){WorldPing p;portENTER_CRITICAL(&worldPingLock);p=worldPing;portEXIT_CRITICAL(&worldPingLock);String out="{\"id\":"+String(p.id)+",\"busy\":"+(p.busy?"true":"false")+",\"target\":"+json(p.target)+",\"error\":"+String(p.error)+",\"sent\":"+String(p.sent)+",\"received\":"+String(p.received)+",\"stale\":"+(p.generation!=networkGeneration?"true":"false")+",\"replies\":[";for(int i=0;i<p.count;i++){if(i)out+=',';out+=String(p.replies[i]);}out+="],\"targets\":[";bool comma=true;out+="{\"ip\":"+json("127.0.0.1")+",\"label\":\"Pocket self-test\"}";if(mode==ROUTER&&WiFi.status()==WL_CONNECTED){out+=",{\"ip\":"+json(WiFi.gatewayIP().toString())+",\"label\":\"Connected gateway\"}";comma=true;}wifi_sta_mac_ip_list_t clients;pingClients(clients);for(int i=0;i<clients.num;i++){IPAddress ip(clients.sta[i].ip.addr);if(ip==IPAddress())continue;if(comma)out+=',';comma=true;out+="{\"ip\":"+json(ip.toString())+",\"label\":"+json("My hotspot client "+packetMac(clients.sta[i].mac))+"}";}return out+"]}";}
uint32_t packetAge(uint32_t now,uint32_t then){return int32_t(now-then)<0?0:now-then;}
String packetsJson(){
  updateExposure();uint32_t now=millis();String out;out.reserve(57344);out="{\"session\":"+json(bootSession)+",\"uptime\":"+String(now)+",\"wifiOn\":"+(wifiCapture?"true":"false")+",\"bleOn\":"+(bleScanRunning?"true":"false")+",\"wifiMs\":"+String(wifiObservedMs)+",\"bleMs\":"+String(bleObservedMs)+",\"wifiFocus\":"+json(wifiFocus)+",\"focusChannel\":"+String(wifiFocusChannel)+",\"records\":[";
  bool comma=false;for(int i=0;i<PacketLedger::CAPACITY;i++){PacketRecord r;portENTER_CRITICAL(&packetLock);r=packets.rows[i];portEXIT_CRITICAL(&packetLock);if(!r.used||packetAge(now,r.last)>120000)continue;if(comma)out+=',';comma=true;
    out+="{\"key\":"+json(String(r.ble?"ble:":"wifi:")+packetMac(r.mac))+",\"id\":"+String(r.id)+",\"n\":"+String(r.count)+",\"bytes\":"+String((double)r.bytes,0)+",\"changes\":"+String(r.changes)+",\"ageMs\":"+String(packetAge(now,r.last))+",\"gapMs\":"+String(r.lastGap)+",\"size\":"+String(r.size)+",\"rssi\":"+String(r.rssi)+",\"channel\":"+String(r.channel)+",\"type\":"+String(r.type)+",\"subtype\":"+String(r.subtype)+",\"mgmt\":"+String(r.management)+",\"data\":"+String(r.data)+",\"control\":"+String(r.control)+",\"beacons\":"+String(r.beacons)+",\"protected\":"+String(r.protectedCount)+",\"retries\":"+String(r.retries)+"}";
  }
  bool focused,ble;uint8_t mac[6];uint32_t generation,total,evicted;int count,head;PacketRecord detail;PacketEvent eventSnapshot[PacketLedger::EVENTS];
  portENTER_CRITICAL(&packetLock);focused=packets.focused;ble=packets.focusBle;memcpy(mac,packets.focusMac,6);generation=packets.focusGeneration;total=packets.eventTotal;count=packets.eventCount;head=packets.eventHead;evicted=packets.evictions;int index=focused?packets.find(ble,mac):-1;if(index>=0)detail=packets.rows[index];memcpy(eventSnapshot,packets.events,sizeof(eventSnapshot));portEXIT_CRITICAL(&packetLock);
  out+="],\"evictions\":"+String(evicted)+",\"focus\":"+json(focused?String(ble?"ble:":"wifi:")+packetMac(mac):"")+",\"generation\":"+String(generation)+",\"eventTotal\":"+String(total)+",\"events\":[";
  for(int j=0;j<count;j++){PacketEvent e=eventSnapshot[(head+PacketLedger::EVENTS-count+j)%PacketLedger::EVENTS];if(j)out+=',';out+="{\"seq\":"+String(e.seq)+",\"ageMs\":"+String(packetAge(now,e.at))+",\"size\":"+String(e.size)+",\"rssi\":"+String(e.rssi)+",\"type\":"+String(e.type)+",\"subtype\":"+String(e.subtype)+",\"channel\":"+String(e.channel)+",\"changed\":"+(e.changed?"true":"false")+",\"protected\":"+(e.encrypted?"true":"false")+",\"retry\":"+(e.retry?"true":"false")+",\"direction\":"+String(e.direction)+"}";}
  out+="],\"payload\":";String hex;for(int i=0;i<detail.payloadLen;i++){char b[3];snprintf(b,3,"%02X",detail.payload[i]);hex+=b;}out+=json(hex)+",\"telemetry\":";auto t=decodeTLM(detail.payload,detail.payloadLen);if(detail.ble&&t.valid)out+="{\"millivolts\":"+String(t.millivolts)+",\"celsius\":"+(t.temperatureValid?String(t.celsius,2):String("null"))+",\"emitted\":"+String(t.emitted)+",\"uptimeSeconds\":"+String(t.tenths/10.0,1)+"}";else out+="null";
  return out+",\"ping\":"+pingJson()+"}";
}
