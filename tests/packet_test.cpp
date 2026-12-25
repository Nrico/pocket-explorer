#include "../src/packet_logic.h"
#include <cassert>
#include <random>
#include <iostream>
int main(){
 uint8_t frame[64]={0x80,0};uint8_t ap[6]={2,3,4,5,6,7},client[6]={4,5,6,7,8,9};memcpy(frame+16,ap,6);memcpy(frame+10,ap,6);FrameInfo f;
 assert(decodeWifiFrame(frame,24,f)&&f.type==0&&f.subtype==8&&f.direction==1&&!memcmp(f.mac,ap,6));
 assert(!decodeWifiFrame(frame,23,f));frame[0]=0x08;frame[1]=0x41;memcpy(frame+4,ap,6);memcpy(frame+10,client,6);assert(decodeWifiFrame(frame,24,f)&&f.type==2&&f.protectedFrame&&f.direction==2);
 frame[1]=0x42;memcpy(frame+10,ap,6);memcpy(frame+4,client,6);assert(decodeWifiFrame(frame,24,f)&&f.direction==1&&!memcmp(f.mac,ap,6));
 frame[1]=3;assert(!decodeWifiFrame(frame,24,f));frame[0]=0xd4;frame[1]=0;memcpy(frame+4,ap,6);assert(decodeWifiFrame(frame,10,f)&&f.type==1&&f.subtype==13);assert(!decodeWifiFrame(frame,9,f));
 uint8_t tlm[]={17,0x16,0xaa,0xfe,0x20,0,0x0b,0xb8,0x19,0x80,0,0,0,12,0,0,2,0x58};auto t=decodeTLM(tlm,sizeof(tlm));assert(t.valid&&t.millivolts==3000&&t.celsius==25.5f&&t.emitted==12&&t.tenths==600);
 tlm[8]=0x80;tlm[9]=0;assert(!decodeTLM(tlm,sizeof(tlm)).temperatureValid);tlm[8]=0xff;tlm[9]=0x80;assert(decodeTLM(tlm,sizeof(tlm)).celsius==-.5f);tlm[5]=1;assert(!decodeTLM(tlm,sizeof(tlm)).valid);assert(!decodeTLM(tlm,8).valid);
 PacketLedger ledger;uint8_t ad[]={2,1,6};ledger.focus(true,ap);ledger.record(true,ap,100,-55,3,0,3,0,false,false,0,ad,3);ledger.record(true,ap,200,-54,3,0,3,0,false,false,0,ad,3);ad[2]=5;ledger.record(true,ap,300,-53,3,0,3,0,false,false,0,ad,3);
 auto i=ledger.find(true,ap);assert(i>=0&&ledger.rows[i].count==3&&ledger.rows[i].changes==1&&ledger.rows[i].lastGap==100&&ledger.rows[i].bytes==9&&ledger.events[2].changed);
 for(int n=0;n<100;n++)ledger.record(true,ap,400+n,-50,3,0,3,0,false,false,0,ad,3);assert(ledger.eventCount==64&&ledger.eventTotal==103&&ledger.events[(ledger.eventHead+63)%64].seq==103);
 for(int n=0;n<400;n++){uint8_t mac[6]={2,0,0,0,uint8_t(n>>8),uint8_t(n)};ledger.record(false,mac,1000+n,-70,200,6,0,8);}
 assert(ledger.find(true,ap)>=0&&ledger.evictions>0);ledger.focus(false,nullptr);assert(!ledger.focused&&ledger.eventCount==0);
 ledger.record(false,ap,0xfffffff0,-60,40,1,0,8);ledger.record(false,ap,10,-60,40,1,0,8);assert(ledger.rows[ledger.find(false,ap)].lastGap==26);
 std::mt19937 rng(12345);for(int n=0;n<50000;n++){uint8_t bytes[96];for(auto& b:bytes)b=rng();size_t len=rng()%97;decodeWifiFrame(bytes,len,f);decodeTLM(bytes,len);}
 std::cout<<"Packet checks passed: frame addressing/bounds, TLM fields, changes, counters, ring overwrite, pinned focus, eviction, timestamp wrap and 50,000 malformed inputs.\n";
}
