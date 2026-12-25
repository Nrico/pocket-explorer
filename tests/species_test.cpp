#include "../src/species.h"
#include <cassert>
#include <cstdio>
#include <random>
#include <vector>
// Run: c++ -std=c++17 -fsanitize=address,undefined tests/species_test.cpp && ./a.out
int main() {
  assert(classifyWifi("DIRECT-4A-HP OfficeJet",3,false)==SP_PRINTER);
  assert(classifyWifi("eduroam",5,false)==SP_OWL);
  assert(classifyWifi("(hidden)",3,false)==SP_GHOST);
  assert(classifyWifi("Cafe Free WiFi",0,false)==SP_COMMONS);
  assert(classifyWifi("Home",0,false)==SP_OPEN);
  assert(classifyWifi("Home",6,false)==SP_KNIGHT);
  assert(classifyWifi("Home",1,false)==SP_FOSSIL);
  assert(classifyWifi("Home",3,true)==SP_ECHO);
  assert(classifyWifi("Home",3,false)==SP_ROUTER);
  assert(classifyWifi("Pat's iPhone",3,false)==SP_HOTSPOT);
  assert(classifyWifi("Tesla Model 3",3,false)==SP_ROAD_W);
  // Apple continuity types from manufacturer data: company 0x004C then type.
  const uint8_t findMy[]={7,0xFF,0x4C,0x00,0x12,0x19,0x10,0x00};
  auto a=parseAdvertisement(findMy,sizeof(findMy)); assert(a.company==0x4C && a.vendorType==0x12);
  assert(classifyBle(a,"",true)==SP_SEEKER);
  const uint8_t pods[]={5,0xFF,0x4C,0x00,0x07,0x19}; a=parseAdvertisement(pods,sizeof(pods)); assert(classifyBle(a,"",true)==SP_PODS);
  const uint8_t fastPair[]={6,0x16,0x2C,0xFE,1,2,3}; a=parseAdvertisement(fastPair,sizeof(fastPair)); assert(a.serviceData16==0xFE2C && classifyBle(a,"",true)==SP_FALCON);
  const uint8_t heart[]={3,3,0x0D,0x18}; a=parseAdvertisement(heart,sizeof(heart)); assert(classifyBle(a,"",false)==SP_HARE);
  const uint8_t many[]={5,3,0x0A,0x18,0x12,0x18}; a=parseAdvertisement(many,sizeof(many)); assert(a.service16==0x180A || a.service16==0x1812);
  const uint8_t watch[]={3,0x19,0xC0,0x00}; a=parseAdvertisement(watch,sizeof(watch)); assert(a.appearance==0xC0 && classifyBle(a,"",true)==SP_TICKTOCK);
  const uint8_t tx[]={2,0x0A,0xF4}; a=parseAdvertisement(tx,sizeof(tx)); assert(a.txPower==-12);
  AdvertisementInfo empty; assert(classifyBle(empty,"",true)==SP_WISP); assert(classifyBle(empty,"Flipper Zero",true)==SP_DOLPHIN);
  assert(classifyBle(empty,"WH-1000XM4",true)==SP_BUNNY); assert(classifyBle(empty,"Garden Lamp",false)==SP_BLIP);
  // Nicknames, personalities and stats are deterministic and bounded.
  char n1[24],n2[24]; nickname(1234,n1,sizeof(n1)); nickname(1234,n2,sizeof(n2)); assert(!strcmp(n1,n2) && strlen(n1)>3);
  char tiny[4]; nickname(99,tiny,sizeof(tiny)); assert(strlen(tiny)<4);
  int shinyCount=0; for(uint32_t h=0;h<48000;h++) shinyCount+=shiny(h*2654435761u); assert(shinyCount>500 && shinyCount<1500);
  for(int rssi=-130;rssi<=10;rssi+=7) for(int auth=-1;auth<12;auth++) { auto s=characterStats(rssi*7919,rssi,auth&1,auth,auth&2,auth*137,auth*600,auth&3); assert(s.pow>=1&&s.pow<=99&&s.spd>=1&&s.spd<=99&&s.def>=1&&s.def<=99&&s.luck>=1&&s.luck<=99); }
  for(int i=0;i<SPECIES_COUNT;i++) assert(SPECIES[i].body<BODY_COUNT && SPECIES[i].rarity<=LEGENDARY && strlen(SPECIES[i].key));
  std::mt19937 rng(77); std::vector<uint8_t> bytes(64);
  for(int run=0;run<50000;run++) { size_t n=rng()%bytes.size(); for(size_t i=0;i<n;i++) bytes[i]=rng(); auto info=parseAdvertisement(bytes.data(),n); classifyBle(info,info.name,rng()&1); }
  std::printf("Species tests passed: %d species, classification, nicknames, stats, 50,000 random advertisements\n",(int)SPECIES_COUNT);
}
