#pragma once
#include <cstdint>
#include <cstddef>
#include <cstring>

inline size_t validUtf8Length(const uint8_t* p,size_t n) {
  if(!n) return 0;
  if(p[0]<0x80) return 1;
  size_t count=p[0]>=0xC2 && p[0]<=0xDF?2:p[0]>=0xE0 && p[0]<=0xEF?3:p[0]>=0xF0 && p[0]<=0xF4?4:0;
  if(!count || count>n) return 0;
  for(size_t i=1;i<count;i++) if((p[i]&0xC0)!=0x80) return 0;
  if((p[0]==0xE0 && p[1]<0xA0)||(p[0]==0xED && p[1]>=0xA0)||(p[0]==0xF0 && p[1]<0x90)||(p[0]==0xF4 && p[1]>=0x90)) return 0;
  return count;
}

inline uint16_t read16(const uint8_t* p) { return (uint16_t(p[0])<<8)|p[1]; }
inline void put16(uint8_t* p,uint16_t n) { p[0]=n>>8; p[1]=n; }
inline bool skipDnsName(const uint8_t* b,size_t n,size_t& i) {
  for(unsigned labels=0;labels<128 && i<n;labels++) {
    unsigned k=b[i++];
    if(!k) return true;
    if((k&0xC0)==0xC0) { if(i>=n) return false; unsigned offset=((k&63)<<8)|b[i++]; return offset<n; }
    if(k>63 || i+k>n) return false;
    i+=k;
  }
  return false;
}
inline bool dnsAddress(const uint8_t* b,size_t n,uint16_t id,uint8_t ip[4]) {
  if(n<12 || read16(b)!=id || !(b[2]&0x80) || (b[2]&2) || (b[3]&15)) return false;
  size_t i=12; unsigned q=read16(b+4), a=read16(b+6);
  if(q>8 || a>64) return false;
  while(q--) { if(!skipDnsName(b,n,i)||i+4>n) return false; i+=4; }
  while(a--) {
    if(!skipDnsName(b,n,i)||i+10>n) return false;
    unsigned type=read16(b+i), klass=read16(b+i+2), len=read16(b+i+8); i+=10;
    if(i+len>n) return false;
    if(type==1 && klass==1 && len==4) { memcpy(ip,b+i,4); return true; }
    i+=len;
  }
  return false;
}
enum class ConnectionState:uint8_t { Disconnected, Checking, DnsFailed, PortalLikely, Online, HttpFailed, SubnetConflict };
inline ConnectionState classifyProbe(bool dns,int httpCode) {
  if(!dns) return ConnectionState::DnsFailed;
  if(httpCode==204) return ConnectionState::Online;
  if(httpCode==200 || (httpCode>=300 && httpCode<=399)) return ConnectionState::PortalLikely;
  return ConnectionState::HttpFailed;
}
inline const char* connectionName(ConnectionState s) {
  switch(s) {
    case ConnectionState::Checking:return "Checking connection";
    case ConnectionState::DnsFailed:return "DNS check failed";
    case ConnectionState::PortalLikely:return "Login may be required";
    case ConnectionState::Online:return "Internet probe passed";
    case ConnectionState::HttpFailed:return "Internet probe failed";
    case ConnectionState::SubnetConflict:return "Address conflict";
    default:return "No uplink connection";
  }
}
inline bool safePortalURL(const char* s) {
  if(strncmp(s,"http://",7) && strncmp(s,"https://",8)) return false;
  const char* host=strstr(s,"://")+3;
  if(!*host || *host=='/' || *host=='?' || *host=='#') return false;
  for(const unsigned char* p=(const unsigned char*)s;*p;p++) if(*p<=32 || *p==127 || *p=='\\') return false;
  return true;
}
struct AdvertisementInfo {
  char name[33]={}, service[38]={};
  int company=-1;
  uint16_t service16=0;
  // Extra clues used to give each advertiser a species. All are unverified
  // claims made by the advertiser itself.
  int appearance=-1, txPower=127, vendorType=-1, vendorSubtype=-1;
  uint16_t serviceData16=0;
  uint8_t flags=0;
  bool hasFlags=false;
};
inline bool knownService16(uint16_t id) {
  return (id>=0x1800 && id<=0x183F) || id==0xFEAA || id==0xFE2C || id==0xFD6F || id==0xFE95 || id==0xFEED || id==0xFEEC || id==0xFD5A || id==0xFE9F || id==0xFEF3 || id==0xFE03;
}
inline AdvertisementInfo parseAdvertisement(const uint8_t* b,size_t len) {
  AdvertisementInfo r;
  const char* hex="0123456789abcdef";
  for(size_t i=0;i<len;) {
    size_t n=b[i]; if(!n || i+n>=len) break;
    uint8_t type=b[i+1]; const uint8_t* data=b+i+2; size_t count=n-1;
    if((type==8 || type==9) && count && (type==9 || !r.name[0])) { size_t k=count<32?count:32; memcpy(r.name,data,k); r.name[k]=0; }
    if(type==0xFF && count>=2) {
      r.company=data[0]|(uint16_t(data[1])<<8);
      if(count>=3) r.vendorType=data[2];
      if(count>=4) r.vendorSubtype=data[3];
    }
    if((type==2 || type==3) && count>=2) {
      // Prefer a recognised UUID when a list advertises several.
      uint16_t chosen=data[0]|(uint16_t(data[1])<<8);
      for(size_t k=0;k+1<count;k+=2) { uint16_t id=data[k]|(uint16_t(data[k+1])<<8); if(knownService16(id)) { chosen=id; break; } }
      r.service16=chosen;
      r.service[0]='0';r.service[1]='x';
      for(int k=0;k<4;k++) r.service[2+k]=hex[(r.service16>>(12-k*4))&15]; r.service[6]=0;
    }
    if((type==6 || type==7) && count>=16 && !r.service[0]) {
      for(int k=0;k<16;k++) { r.service[k*2]=hex[data[15-k]>>4]; r.service[k*2+1]=hex[data[15-k]&15]; } r.service[32]=0;
    }
    if(type==0x16 && count>=2 && !r.serviceData16) r.serviceData16=data[0]|(uint16_t(data[1])<<8);
    if(type==0x19 && count>=2) r.appearance=data[0]|(uint16_t(data[1])<<8);
    if(type==0x0A && count>=1) r.txPower=(int8_t)data[0];
    if(type==0x01 && count>=1) { r.flags=data[0]; r.hasFlags=true; }
    i+=n+1;
  }
  return r;
}
inline const char* serviceName(uint16_t id) {
  switch(id) { case 0x180D:return "Heart rate";case 0x180F:return "Battery";case 0x181A:return "Environmental sensor";case 0x1809:return "Thermometer";case 0x1812:return "HID controller";case 0x180A:return "Device information";case 0xFEAA:return "Eddystone beacon";default:return "Unclassified"; }
}
