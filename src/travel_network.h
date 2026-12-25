#pragma once
#include <WiFiUdp.h>
#include <atomic>
#include "ping/ping_sock.h"
#include "travel_logic.h"

IPAddress localAddress(192,168,4,1);
std::atomic<uint32_t> networkGeneration{0};
String countryCode="US";
struct Diagnostic {
  uint32_t at=0, generation=0;
  int gatewayMs=-1,dnsMs=-1,httpCode=0,httpMs=-1,rssi=-127;
  ConnectionState state=ConnectionState::Disconnected;
  char portal[241]={};
};
struct ReliabilitySample {
  uint32_t at=0,generation=0;
  int16_t gatewayMs=-1,dnsMs=-1,httpCode=0,httpMs=-1,rssi=-127;
  ConnectionState state=ConnectionState::Disconnected;
};
Diagnostic diagnostic;
ReliabilitySample reliability[96];
int reliabilityCount=0,reliabilityHead=0;
std::atomic<bool> diagnosticBusy{false};
uint32_t nextDiagnostic=0;
portMUX_TYPE diagnosticLock=portMUX_INITIALIZER_UNLOCKED;

class DnsRelay {
  WiFiUDP incoming,upstream;
  struct Pending { bool used=false; IPAddress client; uint16_t port=0,id=0,relayId=0; uint32_t at=0; uint16_t len=0; uint8_t packet[1232]; };
  Pending slots[4];
  uint8_t bytes[1232];
  bool enabled=false;
public:
  void begin() {
    incoming.stop(); upstream.stop();
    for(auto &s:slots) s.used=false;
    enabled=incoming.begin(localAddress,53) && upstream.begin(0);
  }
  void fail(Pending& s) {
    s.packet[0]=s.id>>8; s.packet[1]=s.id;
    s.packet[2]=(s.packet[2]&1)|0x80; s.packet[3]=0x82;
    memset(s.packet+6,0,6);
    incoming.beginPacket(s.client,s.port); incoming.write(s.packet,s.len); incoming.endPacket(); s.used=false;
  }
  void poll() {
    if(!enabled) return;
    int n=incoming.parsePacket();
    if(n>0) {
      IPAddress client=incoming.remoteIP(); uint16_t port=incoming.remotePort();
      int count=incoming.read(bytes,sizeof(bytes)); incoming.clear();
      if((((uint32_t)client & (uint32_t)IPAddress(255,255,255,0))==((uint32_t)localAddress & (uint32_t)IPAddress(255,255,255,0))) && n<=1232 && count==n && n>=12 && !(bytes[2]&0x80) && read16(bytes+4)==1) {
        Pending* slot=nullptr; for(auto &s:slots) if(!s.used) { slot=&s; break; }
        if(slot) {
          auto &s=*slot; s.used=true; s.client=client; s.port=port; s.id=read16(bytes); s.len=count; s.at=millis(); memcpy(s.packet,bytes,count);
          if(WiFi.status()!=WL_CONNECTED || WiFi.dnsIP()==IPAddress() || WiFi.dnsIP()==localAddress) fail(s);
          else {
            // IDs are unique among active slots; responses must also originate
            // from the configured uplink resolver.
            s.relayId=(uint16_t)esp_random();
            for(int tries=0;tries<8;tries++) { bool duplicate=false; for(auto &other:slots) if(&other!=&s && other.used && other.relayId==s.relayId) duplicate=true; if(!duplicate) break; s.relayId++; }
            put16(bytes,s.relayId); upstream.beginPacket(WiFi.dnsIP(),53); upstream.write(bytes,count); if(!upstream.endPacket()) fail(s);
          }
        }
      }
    }
    n=upstream.parsePacket();
    if(n>0) {
      IPAddress source=upstream.remoteIP(); uint16_t port=upstream.remotePort(); int count=upstream.read(bytes,sizeof(bytes)); upstream.clear();
      if(n<=1232 && count==n && count>=12 && source==WiFi.dnsIP() && port==53 && (bytes[2]&0x80)) {
        for(auto &s:slots) if(s.used && s.relayId==read16(bytes)) {
          put16(bytes,s.id); incoming.beginPacket(s.client,s.port); incoming.write(bytes,count); incoming.endPacket(); s.used=false; break;
        }
      }
    }
    for(auto &s:slots) if(s.used && uint32_t(millis()-s.at)>2500) fail(s);
  }
};
DnsRelay dnsRelay;

static SemaphoreHandle_t pingDone=nullptr;
static int gatewayReply=-1;
void pingSuccess(esp_ping_handle_t handle,void*) { uint32_t ms=0; esp_ping_get_profile(handle,ESP_PING_PROF_TIMEGAP,&ms,sizeof(ms)); gatewayReply=ms; }
void pingEnd(esp_ping_handle_t,void*) { xSemaphoreGive(pingDone); }
int pingGateway(IPAddress gateway) {
  if(!pingDone) pingDone=xSemaphoreCreateBinary();
  if(!pingDone) return -1;
  while(xSemaphoreTake(pingDone,0)==pdTRUE) {}
  gatewayReply=-1;
  esp_ping_config_t cfg=ESP_PING_DEFAULT_CONFIG(); cfg.count=1; cfg.timeout_ms=1000; cfg.interval_ms=1;
  IP_ADDR4(&cfg.target_addr,gateway[0],gateway[1],gateway[2],gateway[3]);
  esp_ping_callbacks_t cb={}; cb.on_ping_success=pingSuccess; cb.on_ping_end=pingEnd;
  esp_ping_handle_t handle;
  if(esp_ping_new_session(&cfg,&cb,&handle)!=ESP_OK) return -1;
  if(esp_ping_start(handle)==ESP_OK) xSemaphoreTake(pingDone,pdMS_TO_TICKS(1800));
  esp_ping_stop(handle); esp_ping_delete_session(handle);
  return gatewayReply;
}
bool resolveProbe(IPAddress resolver,IPAddress& target,int& latency) {
  const char* host="connectivitycheck.gstatic.com";
  uint8_t query[96]={}, response[1232]; uint16_t id=esp_random(); put16(query,id); query[2]=1; query[5]=1;
  size_t k=12; const char* p=host;
  while(*p) { const char* dot=strchr(p,'.'); size_t n=dot?size_t(dot-p):strlen(p); query[k++]=n; memcpy(query+k,p,n); k+=n; p+=n; if(*p=='.') p++; }
  query[k++]=0; put16(query+k,1); k+=2; put16(query+k,1); k+=2;
  WiFiUDP udp; if(!udp.begin(0)) return false;
  uint32_t at=millis(); udp.beginPacket(resolver,53); udp.write(query,k);
  if(!udp.endPacket()) { udp.stop(); return false; }
  bool ok=false;
  while(uint32_t(millis()-at)<2200) {
    int n=udp.parsePacket();
    if(n>0) {
      bool source=udp.remoteIP()==resolver && udp.remotePort()==53;
      int count=udp.read(response,sizeof(response)); udp.clear(); uint8_t ip[4];
      if(source && n<=1232 && count==n && dnsAddress(response,count,id,ip)) { target=IPAddress(ip); latency=millis()-at; ok=true; break; }
    }
    vTaskDelay(pdMS_TO_TICKS(10));
  }
  udp.stop(); return ok;
}
bool boundedLine(WiFiClient& client,String& line,uint32_t deadline) {
  line="";
  while((int32_t)(millis()-deadline)<0) {
    if(client.available()) {
      char c=client.read(); if(c=='\n') { line.trim(); return true; }
      if(line.length()>=384) return false;
      if(c!='\r') line+=c;
    } else if(!client.connected()) return false;
    else vTaskDelay(1);
  }
  return false;
}
void diagnosticTask(void* queuedGeneration) {
  Diagnostic result; result.at=millis(); result.generation=(uint32_t)(uintptr_t)queuedGeneration; result.rssi=WiFi.RSSI();
  IPAddress gateway=WiFi.gatewayIP(), resolver=WiFi.dnsIP(), target;
  result.gatewayMs=pingGateway(gateway);
  bool dns=resolveProbe(resolver,target,result.dnsMs);
  if(dns) {
    WiFiClient client;
    uint32_t at=millis();
    if(client.connect(target,80,1800)) {
      client.print("GET /generate_204 HTTP/1.1\r\nHost: connectivitycheck.gstatic.com\r\nConnection: close\r\nUser-Agent: PocketExplorer/2\r\n\r\n");
      String line; uint32_t deadline=millis()+2200;
      if(boundedLine(client,line,deadline) && line.startsWith("HTTP/1.")) result.httpCode=line.substring(9,12).toInt();
      for(int i=0;i<25;i++) {
        if(!boundedLine(client,line,deadline)||!line.length()) break;
        String lower=line; lower.toLowerCase();
        if(lower.startsWith("location:")) {
          String location=line.substring(9); location.trim();
          if(location.startsWith("/")) location="http://connectivitycheck.gstatic.com"+location;
          if(location.length()<sizeof(result.portal) && safePortalURL(location.c_str())) strlcpy(result.portal,location.c_str(),sizeof(result.portal));
        }
      }
    }
    result.httpMs=millis()-at; client.stop();
  }
  result.state=classifyProbe(dns,result.httpCode);
  portENTER_CRITICAL(&diagnosticLock);
  if(result.generation==networkGeneration) {
    diagnostic=result;
    auto &row=reliability[reliabilityHead]; row.at=result.at; row.generation=result.generation; row.gatewayMs=result.gatewayMs;
    row.dnsMs=result.dnsMs; row.httpCode=result.httpCode; row.httpMs=result.httpMs; row.rssi=result.rssi; row.state=result.state;
    reliabilityHead=(reliabilityHead+1)%96; reliabilityCount=min(96,reliabilityCount+1);
  }
  diagnosticBusy=false;
  portEXIT_CRITICAL(&diagnosticLock);
  vTaskDelete(nullptr);
}
void startDiagnostic() {
  if(diagnosticBusy || WiFi.status()!=WL_CONNECTED) return;
  diagnosticBusy=true;
  if(xTaskCreate(diagnosticTask,"travel-check",6144,(void*)(uintptr_t)networkGeneration.load(),1,nullptr)!=pdPASS) diagnosticBusy=false;
  nextDiagnostic=millis()+20000;
}
void clearDiagnostic() {
  portENTER_CRITICAL(&diagnosticLock); networkGeneration++; diagnostic=Diagnostic{}; portEXIT_CRITICAL(&diagnosticLock);
  nextDiagnostic=0;
}
Diagnostic readDiagnostic() { Diagnostic d; portENTER_CRITICAL(&diagnosticLock); d=diagnostic; portEXIT_CRITICAL(&diagnosticLock); return d; }
bool sameUplinkSubnet(IPAddress address) {
  uint32_t mask=(uint32_t)WiFi.subnetMask();
  // Local /24 and uplink subnet overlap if their shared prefix matches.
  uint32_t common=mask & (uint32_t)IPAddress(255,255,255,0);
  return (((uint32_t)address)&common)==(((uint32_t)WiFi.localIP())&common);
}
bool configureHotspot(IPAddress address) {
  localAddress=address;
  IPAddress lease=address; lease[3]=2;
  bool ok=WiFi.softAPConfig(address,address,IPAddress(255,255,255,0),lease,address);
  ok=WiFi.softAP(apName.c_str(),apPass.c_str(),1,0,4) && ok;
  dnsRelay.begin(); return ok;
}
bool avoidSubnetConflict() {
  if(!sameUplinkSubnet(localAddress)) return true;
  for(IPAddress candidate:{IPAddress(192,168,44,1),IPAddress(10,42,0,1),IPAddress(172,31,249,1)}) {
    if(!sameUplinkSubnet(candidate)) {
      bool ok=configureHotspot(candidate);
      message="Rejoin hotspot: "+candidate.toString();
      Serial.printf("HOTSPOT address changed to %s; reconnect clients\n",candidate.toString().c_str());
      return ok;
    }
  }
  message="Address conflict"; return false;
}
