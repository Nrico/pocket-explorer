#include "../src/travel_logic.h"
#include <cassert>
#include <cstdio>
#include <vector>
#include <random>

int main() {
  const uint8_t accent[]={0xC3,0xA0},euro[]={0xE2,0x82,0xAC},face[]={0xF0,0x9F,0x98,0x80},surrogate[]={0xED,0xA0,0x80};
  assert(validUtf8Length(accent,2)==2 && validUtf8Length(accent,1)==0);
  assert(validUtf8Length(euro,3)==3 && validUtf8Length(face,4)==4);
  assert(validUtf8Length(surrogate,3)==0);
  std::vector<uint8_t> dns={0x12,0x34,0x81,0x80,0,1,0,1,0,0,0,0,
    7,'e','x','a','m','p','l','e',3,'c','o','m',0,0,1,0,1,
    0xC0,0x0C,0,1,0,1,0,0,0,60,0,4,1,2,3,4};
  uint8_t ip[4];
  assert(dnsAddress(dns.data(),dns.size(),0x1234,ip)); assert(ip[0]==1&&ip[3]==4);
  assert(!dnsAddress(dns.data(),dns.size(),0x4321,ip));
  for(size_t n=0;n<dns.size();n++) assert(!dnsAddress(dns.data(),n,0x1234,ip));
  auto malformed=dns; malformed[29]=0xC0; malformed[30]=255;
  assert(!dnsAddress(malformed.data(),malformed.size(),0x1234,ip));
  malformed=dns; malformed[3]|=3; assert(!dnsAddress(malformed.data(),malformed.size(),0x1234,ip));
  malformed=dns; malformed[2]|=2; assert(!dnsAddress(malformed.data(),malformed.size(),0x1234,ip));
  malformed=dns; malformed[39]=0xFF; malformed[40]=0xFF; assert(!dnsAddress(malformed.data(),malformed.size(),0x1234,ip));

  const uint8_t adv[]={4,9,'B','a','g',3,3,0x0F,0x18,4,0xFF,0x4C,0,0x01};
  auto info=parseAdvertisement(adv,sizeof(adv));
  assert(!strcmp(info.name,"Bag")); assert(info.company==76); assert(info.service16==0x180F); assert(!strcmp(info.service,"0x180f"));
  assert(!strcmp(serviceName(info.service16),"Battery"));
  const uint8_t truncated[]={30,9,'a','b'}; info=parseAdvertisement(truncated,sizeof(truncated)); assert(!info.name[0]);
  const uint8_t zero[]={0,9,1}; info=parseAdvertisement(zero,sizeof(zero)); assert(!info.name[0]);
  uint8_t uuid[18]={17,7}; for(int i=0;i<16;i++) uuid[2+i]=i;
  info=parseAdvertisement(uuid,sizeof(uuid)); assert(!strcmp(info.service,"0f0e0d0c0b0a09080706050403020100"));

  assert(classifyProbe(false,204)==ConnectionState::DnsFailed);
  assert(classifyProbe(true,204)==ConnectionState::Online);
  assert(classifyProbe(true,200)==ConnectionState::PortalLikely);
  assert(classifyProbe(true,302)==ConnectionState::PortalLikely);
  assert(classifyProbe(true,503)==ConnectionState::HttpFailed);
  assert(classifyProbe(true,0)==ConnectionState::HttpFailed);
  assert(safePortalURL("http://hotel.example/login?a=1"));
  assert(safePortalURL("https://hotel.example/"));
  for(const char* s:{"javascript:alert(1)","//evil.example/","http:///path","http://?x","http://hotel.example/\r\nheader","http://hotel.example\\evil"}) assert(!safePortalURL(s));

  // Public RF and DNS inputs can be malformed: exercise bounded parsers with
  // reproducible random data under AddressSanitizer/UndefinedBehaviorSanitizer.
  std::mt19937 rng(1234); std::vector<uint8_t> bytes(1500);
  for(int run=0;run<20000;run++) {
    size_t n=rng()%bytes.size(); for(size_t i=0;i<n;i++) bytes[i]=rng();
    dnsAddress(bytes.data(),n,rng(),ip); parseAdvertisement(bytes.data(),n);
  }
  std::puts("DNS, advertisement, portal classification and URL tests passed; 20,000 malformed-input trials clean");
}
