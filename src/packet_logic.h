#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>

struct FrameInfo {
  uint8_t mac[6]={}, alternate[6]={}, type=0,subtype=0,direction=0;
  bool protectedFrame=false,retry=false,alternateValid=false;
};
inline bool unicastMac(const uint8_t* m) { uint8_t any=0;for(int i=0;i<6;i++)any|=m[i];return any&&!(m[0]&1); }
inline bool decodeWifiFrame(const uint8_t* p,size_t n,FrameInfo& f) {
  f=FrameInfo{};if(!p||n<2)return false;uint16_t fc=p[0]|uint16_t(p[1])<<8;
  if(fc&3)return false;f.type=(fc>>2)&3;f.subtype=(fc>>4)&15;f.retry=fc&0x0800;f.protectedFrame=fc&0x4000;
  if(f.type==1){size_t need=(f.subtype==12||f.subtype==13)?10:16;if(n<need)return false;memcpy(f.mac,p+4,6);if(need>=16){memcpy(f.alternate,p+10,6);f.alternateValid=unicastMac(f.alternate);}return unicastMac(f.mac)||f.alternateValid;}
  if((f.type!=0&&f.type!=2)||n<24)return false;
  unsigned ds=(fc>>8)&3;if(f.type==2&&ds==3)return false;
  const uint8_t* bssid=f.type==0||ds==0?p+16:ds==1?p+4:p+10;
  memcpy(f.mac,bssid,6);if(!unicastMac(f.mac))return false;
  f.direction=!memcmp(p+10,bssid,6)?1:!memcmp(p+4,bssid,6)?2:0;return true;
}
struct BroadcastTelemetry { bool valid=false,temperatureValid=false;uint16_t millivolts=0;float celsius=0;uint32_t emitted=0,tenths=0; };
inline uint32_t packetBE32(const uint8_t* p){return uint32_t(p[0])<<24|uint32_t(p[1])<<16|uint32_t(p[2])<<8|p[3];}
inline BroadcastTelemetry decodeTLM(const uint8_t* p,size_t n){
  BroadcastTelemetry out;if(!p)return out;
  for(size_t at=0;at<n;){size_t len=p[at++];if(!len)break;if(len>n-at)break;
    if(len==17&&p[at]==0x16&&p[at+1]==0xaa&&p[at+2]==0xfe&&p[at+3]==0x20&&p[at+4]==0){const uint8_t* t=p+at+3;out.valid=true;out.millivolts=uint16_t(t[2])<<8|t[3];uint16_t temp=uint16_t(t[4])<<8|t[5];out.temperatureValid=temp!=0x8000;out.celsius=int16_t(temp)/256.0f;out.emitted=packetBE32(t+6);out.tenths=packetBE32(t+10);return out;}at+=len;
  }return out;
}
struct PacketRecord {
  bool used=false,ble=false;uint8_t mac[6]={};uint32_t id=0,count=0,changes=0,first=0,last=0,lastGap=0;
  uint64_t bytes=0;uint32_t management=0,data=0,control=0,beacons=0,protectedCount=0,retries=0;
  uint16_t size=0;int8_t rssi=-127;uint8_t channel=0,type=0,subtype=0,payloadLen=0,payload[31]={};
};
struct PacketEvent { uint32_t at=0,seq=0;uint16_t size=0;int8_t rssi=-127;uint8_t type=0,subtype=0,channel=0,direction=0;bool changed=false,encrypted=false,retry=false; };
struct PacketLedger {
  static constexpr int CAPACITY=128,EVENTS=64;
  PacketRecord rows[CAPACITY];PacketEvent events[EVENTS];
  uint32_t nextId=0,eventTotal=0,evictions=0;int eventHead=0,eventCount=0;
  bool focused=false,focusBle=false;uint8_t focusMac[6]={};uint32_t focusGeneration=0;
  int find(bool ble,const uint8_t* mac)const{for(int i=0;i<CAPACITY;i++)if(rows[i].used&&rows[i].ble==ble&&!memcmp(rows[i].mac,mac,6))return i;return -1;}
  bool isFocus(bool ble,const uint8_t* mac)const{return focused&&ble==focusBle&&!memcmp(mac,focusMac,6);}
  void focus(bool ble,const uint8_t* mac){if(mac&&isFocus(ble,mac))return;focused=mac;focusBle=ble;if(mac)memcpy(focusMac,mac,6);eventHead=eventCount=eventTotal=0;focusGeneration++;}
  void record(bool ble,const uint8_t* mac,uint32_t now,int rssi,uint16_t size,uint8_t channel,uint8_t type,uint8_t subtype,bool encrypted=false,bool retry=false,uint8_t direction=0,const uint8_t* payload=nullptr,size_t payloadLen=0){
    int i=find(ble,mac);if(i<0){for(int j=0;j<CAPACITY;j++)if(!rows[j].used){i=j;break;}}
    if(i<0){uint32_t age=0;for(int j=0;j<CAPACITY;j++)if(!isFocus(rows[j].ble,rows[j].mac)&&(i<0||uint32_t(now-rows[j].last)>=age)){i=j;age=now-rows[j].last;}if(i<0)return;evictions++;}
    auto& r=rows[i];if(!r.used||r.ble!=ble||memcmp(r.mac,mac,6)){r=PacketRecord{};r.used=true;r.ble=ble;memcpy(r.mac,mac,6);r.id=++nextId;r.first=now;}
    if(!payload)payloadLen=0;if(payloadLen>31)payloadLen=31;bool changed=ble&&r.count&&(r.payloadLen!=payloadLen||(payloadLen&&memcmp(r.payload,payload,payloadLen)));
    if(ble){r.payloadLen=payloadLen;if(payloadLen&&payload)memcpy(r.payload,payload,payloadLen);if(changed)r.changes++;}
    r.lastGap=r.count?now-r.last:0;r.last=now;r.count++;r.bytes+=size;r.size=size;r.rssi=rssi;r.channel=channel;r.type=type;r.subtype=subtype;
    if(!ble){if(type==0)r.management++;if(type==1)r.control++;if(type==2)r.data++;if(type==0&&subtype==8)r.beacons++;if(encrypted)r.protectedCount++;if(retry)r.retries++;}
    if(isFocus(ble,mac)){auto& e=events[eventHead];e={};e.at=now;e.seq=++eventTotal;e.size=size;e.rssi=rssi;e.type=type;e.subtype=subtype;e.channel=channel;e.changed=changed;e.encrypted=encrypted;e.retry=retry;e.direction=direction;eventHead=(eventHead+1)%EVENTS;if(eventCount<EVENTS)eventCount++;}
  }
};
