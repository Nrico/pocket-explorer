#pragma once
#include "world_layout.h"
#include "dex.h"
#include "theme.h"
using namespace neon;
// Radio World on the 128x128 board screen. All drawing uses logical
// coordinates; Screen applies the established IMU rotation.
//
// Views: WILDS (follow / tour the habitat), RADAR (rings by signal strength),
// CARD (trading card), HUNT (walk toward a signal: hot/cold), BATTLE (turn-
// based duel using card stats), DEX (collection), MENU (hold OK).
uint32_t worldHash(const char* s) { return speciesHash(s); }
struct BoardInhabitant {
  char name[33],address[18]; uint32_t id; int16_t rssi,company; uint8_t channel,auth,species,extra; bool ble,randomAddr; uint16_t service;
  int8_t history[16]; uint8_t historyCount,historyHead; uint32_t seen,first;
};
BoardInhabitant boardRows[112];
int boardCount=0; String boardSelected; bool boardFollow=false,boardCard=false;
String worldSharedKey; uint32_t worldSelectionRevision=0;
void publishBoardSelection(){int colon=boardSelected.startsWith("b")?1:0;worldSharedKey=String(colon?"ble:":"wifi:")+boardSelected.substring(1);worldSelectionRevision++;}
float boardX=0,boardY=0,boardZoom=.35f,userZoom=1.f; uint32_t boardTourAt=0,boardLastAt=0;

enum WorldView : uint8_t { WV_WILDS, WV_RADAR, WV_CARD, WV_HUNT, WV_BATTLE, WV_DEX, WV_MENU };
WorldView worldView=WV_WILDS, cardReturn=WV_WILDS;
int cardPage=0, menuIndex=0, dexIndex=0, dexPage=0;
uint32_t zoomHintUntil=0;

// ---------------------------------------------------------------- RGB LED
// The S3 Mini Pro's RGB LED (data GPIO8, power GPIO7). Kept dim.
bool ledReady=false; uint32_t ledFlashUntil=0; uint8_t ledR=0,ledG=0,ledB=0,ledLast=255;
void ledSet(uint8_t r,uint8_t g,uint8_t b) {
  if(!ledReady) { pinMode(7,OUTPUT); digitalWrite(7,HIGH); ledReady=true; }
  uint8_t sig=(r^(g<<2)^(b<<4));
  if(r==ledR&&g==ledG&&b==ledB&&ledLast==sig) return;
  ledR=r;ledG=g;ledB=b;ledLast=sig; neopixelWrite(8,r,g,b);
}
void ledOff() { if(ledReady) ledSet(0,0,0); }
void ledFlash565(uint16_t c,uint32_t ms) { ledFlashUntil=millis()+ms; ledSet(((c>>11)&31)>>1,((c>>5)&63)>>2,(c&31)>>1); }

// ---------------------------------------------------------------- collection
void collectBoardWorld() {
  boardCount=0; const uint32_t now=millis();
  auto add=[&](const Radio& r,bool ble) {
    if(!r.addr[0]||uint32_t(now-r.seen)>(ble?75000u:60000u)||boardCount>=112)return;
    auto &n=boardRows[boardCount++]; memcpy(n.name,r.name,33);memcpy(n.address,r.addr,18);n.id=worldHash(r.addr)^(ble?0x9e3779b9u:0);
    n.rssi=r.rssi;n.channel=r.channel;n.auth=r.auth;n.ble=ble;n.service=r.service16?r.service16:r.serviceData16;n.company=r.company;n.species=r.species<SPECIES_COUNT?r.species:SP_BLIP;n.extra=r.extra;n.randomAddr=r.randomAddr;
    n.historyCount=r.historyCount;n.historyHead=r.historyHead;memcpy(n.history,r.history,16);n.seen=r.seen;n.first=r.first?r.first:r.seen;
  };
  for(int i=0;i<wifiCount;i++) add(wifiRows[i],false);
  int count; portENTER_CRITICAL(&bleLock);count=bleCount;portEXIT_CRITICAL(&bleLock);
  for(int i=0;i<count;i++) { Radio r;portENTER_CRITICAL(&bleLock);r=bleRows[i];portEXIT_CRITICAL(&bleLock);add(r,true); }
  // Identity order remains stable when RSSI sorting changes the scan results.
  for(int i=1;i<boardCount;i++){auto n=boardRows[i];int j=i;while(j&&boardRows[j-1].id>n.id){boardRows[j]=boardRows[j-1];j--;}boardRows[j]=n;}
}
int boardIndex() { for(int i=0;i<boardCount;i++)if(boardSelected==String(boardRows[i].ble?"b":"w")+boardRows[i].address)return i;return -1; }
void boardChoose(int i) { if(!boardCount)return;i=(i%boardCount+boardCount)%boardCount;boardSelected=String(boardRows[i].ble?"b":"w")+boardRows[i].address;boardTourAt=millis(); }
const SpeciesInfo& speciesOf(const BoardInhabitant& n) { return SPECIES[n.species]; }
String nickOf(const BoardInhabitant& n) { char b[24]; nickname(n.id,b,sizeof(b)); return b; }
String realName(const BoardInhabitant& n) { bool hidden=!n.name[0]||!strcmp(n.name,"(hidden)")||!strcmp(n.name,"(unnamed)"); return hidden?String(n.ble?"(no name)":"(hidden)"):String(n.name); }
struct PacketGlance { uint32_t count=0,last=0,gap=0; };
PacketGlance packetGlance(const BoardInhabitant& n) {
  PacketGlance g; uint8_t mac[6]; if(!parsePacketMac(n.address,mac)) return g;
  portENTER_CRITICAL(&packetLock); int r=packets.find(n.ble,mac);
  if(r>=0){ auto &row=packets.rows[r]; g.count=row.count; g.last=row.last; g.gap=row.count>1?(row.last-row.first)/(row.count-1):row.lastGap; }
  portEXIT_CRITICAL(&packetLock); return g;
}
Stats statsOf(const BoardInhabitant& n) {
  PacketGlance g=packetGlance(n);
  return characterStats(n.id,n.rssi,n.ble,n.auth,n.randomAddr,g.gap,(millis()-n.first)/1000,speciesOf(n).rarity);
}

// ---------------------------------------------------------------- homes
// Every inhabitant gets a stable spiral slot when it arrives, so neighbours
// never pile onto the same spot. Slots free up after inhabitants leave.
struct Home { uint32_t id=0,lastSeen=0,lastCount=0,pulseAt=0; uint16_t slot=0; bool used=false; };
Home homes[128];
WorldPoint slotPoint(int slot,uint32_t id) {
  float x=0,y=0;
  if(slot>0) {
    int ring=(int)ceilf((sqrtf(slot+1)-1)/2), side=ring*2, offset=slot-(2*ring-1)*(2*ring-1);
    if(offset<side){x=ring;y=-ring+1+offset;} else if(offset<side*2){x=ring-1-(offset-side);y=ring;}
    else if(offset<side*3){x=-ring;y=ring-1-(offset-side*2);} else {x=-ring+1+(offset-side*3);y=-ring;}
  }
  return {x*46+float(int(id%15)-7),y*42+float(int((id>>4)%13)-6)};
}
Home& homeFor(const BoardInhabitant& n,uint32_t now) {
  int freeIndex=-1,oldest=0;
  for(int i=0;i<128;i++) {
    if(homes[i].used&&homes[i].id==n.id) { homes[i].lastSeen=now; return homes[i]; }
    if(!homes[i].used&&freeIndex<0) freeIndex=i;
    if(homes[i].lastSeen<homes[oldest].lastSeen) oldest=i;
  }
  int index=freeIndex;
  if(index<0) index=oldest;
  // Release homes that have been empty for a while so slots near the middle get reused.
  for(int i=0;i<128;i++) if(homes[i].used && uint32_t(now-homes[i].lastSeen)>90000) homes[i].used=false;
  bool taken[160]={};
  for(int i=0;i<128;i++) if(homes[i].used && i!=index && homes[i].slot<160) taken[homes[i].slot]=true;
  int slot=0; while(slot<159&&taken[slot]) slot++;
  Home h; h.id=n.id; h.slot=slot; h.used=true; h.lastSeen=now; homes[index]=h;
  if(dexNotice(n.id,n.species,shiny(n.id)) && mode==WORLD) ledFlash565(speciesOf(n).color,180);
  return homes[index];
}
WorldPoint homePoint(const BoardInhabitant& n,uint32_t now) { return slotPoint(homeFor(n,now).slot,n.id); }
// Mingling: everybody drifts around their home.
WorldPoint livePoint(const BoardInhabitant& n,float t,uint32_t now) {
  WorldPoint p=homePoint(n,now); float phase=(n.id%628)*.01f, wander=n.ble?11.f:7.f;
  return {p.x+sinf(t*.37f+phase)*wander+sinf(t*.83f+phase*2)*3,p.y+cosf(t*.29f+phase*1.3f)*wander*.8f};
}

// ---------------------------------------------------------------- look
struct Look { uint8_t body,eyes,mouth,pattern,hat; uint16_t main,dark,light,accent; bool shiny; uint8_t rarity; };
uint16_t mix565(uint16_t a,uint16_t b,int t) { // t 0..8 toward b
  int r=((a>>11)*(8-t)+(b>>11)*t)/8, g=(((a>>5)&63)*(8-t)+((b>>5)&63)*t)/8, bl=((a&31)*(8-t)+(b&31)*t)/8;
  return (r<<11)|(g<<5)|bl;
}
uint16_t hueColor(uint32_t h) {
  static const uint16_t wheel[12]={0xF8A6,0xFC40,0xFEA0,0xAFE0,0x2FE5,0x07F3,0x07FF,0x349F,0x6A9F,0xA81F,0xF81B,0xF8D0};
  return wheel[h%12];
}
Look lookFor(uint32_t id,uint8_t species,bool ble,int channel) {
  BoardInhabitant n={}; n.id=id; n.species=species<SPECIES_COUNT?species:SP_BLIP; n.ble=ble; n.channel=channel;
  const auto& sp=speciesOf(n); Look k; uint32_t h=n.id*2654435761u;
  k.body=sp.body; k.rarity=sp.rarity; k.shiny=shiny(n.id);
  // Common folk vary their silhouette; rarer species keep a signature body.
  static const uint8_t commonBodies[6]={BODY_BLOB,BODY_SLIME,BODY_CAT,BODY_GHOST,BODY_JELLY,BODY_FISH};
  if(sp.rarity<=UNCOMMON && ((h>>17)&1)) k.body=commonBodies[(h>>18)%6];
  k.main=mix565(sp.color,hueColor(h>>20),sp.rarity==COMMON?5:sp.rarity==UNCOMMON?3:2);
  if(k.shiny) k.main=0xFEA0;
  k.dark=mix565(k.main,0x0000,4); k.light=mix565(k.main,0xFFFF,4); k.accent=hueColor(h>>8);
  if(!n.ble && n.channel) k.accent=hueColor(n.channel*5);
  k.eyes=(h>>3)%4; k.mouth=(h>>6)%4; k.pattern=(h>>9)%4;
  k.hat=sp.rarity==LEGENDARY?1:((h>>12)%7==0?2:(h>>12)%7==1?3:(h>>12)%7==2?4:0); // crown, bow, cap, sprout
  return k;
}
Look lookOf(const BoardInhabitant& n) { return lookFor(n.id,n.species,n.ble,n.channel); }
// Shared with the phone page so a character looks the same everywhere.
String lookJson(uint32_t id,uint8_t species,bool ble,int channel) {
  Look k=lookFor(id,species,ble,channel);
  return "["+String(k.body)+","+String(k.main)+","+String(k.dark)+","+String(k.light)+","+String(k.accent)+","+String(k.eyes)+","+String(k.mouth)+","+String(k.pattern)+","+String(k.hat)+","+String(k.shiny?1:0)+"]";
}
String statsJson(const char* address,uint32_t id,int rssi,bool ble,int auth,bool randomAddr,uint32_t first,uint8_t species) {
  BoardInhabitant n={}; strlcpy(n.address,address,18); n.ble=ble; PacketGlance g=packetGlance(n);
  Stats st=characterStats(id,rssi,ble,auth,randomAddr,g.gap,first?(millis()-first)/1000:0,SPECIES[species<SPECIES_COUNT?species:SP_BLIP].rarity);
  return "["+String(st.pow)+","+String(st.spd)+","+String(st.def)+","+String(st.luck)+","+String(st.level)+","+String(st.hp)+"]";
}
inline uint32_t id_bits(const BoardInhabitant& n){ return n.id>>9; }
enum Mood : uint8_t { MOOD_CALM, MOOD_EXCITED, MOOD_SLEEPY, MOOD_LEAVING, MOOD_CHATTY };
Mood moodOf(const BoardInhabitant& n,uint32_t now,uint32_t pulseAt) {
  if(uint32_t(now-n.seen)>20000) return MOOD_SLEEPY;
  if(pulseAt && uint32_t(now-pulseAt)<800 && (id_bits(n)&3)==0) return MOOD_CHATTY;
  if(n.historyCount>=4) {
    int a=n.history[(n.historyHead+16-n.historyCount)%16], b=n.history[(n.historyHead+15)%16];
    if(b-a>=6) return MOOD_EXCITED; if(a-b>=6) return MOOD_LEAVING;
  }
  return MOOD_CALM;
}
const char* moodName(Mood m) { static const char* names[]={"Calm","Excited!","Dozing","Wandering off","Chatty"}; return names[m]; }

// ---------------------------------------------------------------- sprite
template<class Surface> void eyesAt(Surface& s,int x,int y,int z,const Look& k,float t,uint32_t id,Mood mood) {
  bool blink=sinf(t*.9f+id%100)>.985f || mood==MOOD_SLEEPY;
  int gap=max(2,z*2/5), e=z>=9?2:1, look=(int)(sinf(t*.5f+id%37)*(z>=8?1.4f:.6f));
  if(k.eyes==3 && z>=6) { // cyclops
    if(blink) { s.rect(x-e-1,y,e*2+3,1,0x0841); return; }
    s.oval(x,y,e+2,e+2,0xCFFF); s.oval(x+look,y,e,e,0x0841); s.pixel(x+look-1,y-1,0xFFFF); return;
  }
  for(int side=-1;side<=1;side+=2) {
    int ex=x+side*gap;
    if(blink || k.eyes==2) { s.rect(ex-e,y,e*2+1,1,0x0841); if(k.eyes==2&&!blink) s.pixel(ex,y+1,0x0841); continue; }
    if(k.eyes==1 && z>=7) { s.oval(ex,y,e+1,e+2,0xCFFF); s.oval(ex+look,y+1,e,e,0x0841); s.pixel(ex+look-1,y,0xFFFF); }
    else { s.rect(ex-e/2,y-e/2,e+1,e+1,0xFFFF); s.rect(ex+(look>0?1:0)-e/2+(e>1?0:0),y-e/2+(e>1?1:0),e,e,0x0841); }
  }
  if(z>=9) { s.pixel(x-gap-e-1,y+e+2,0xF9B6); s.pixel(x+gap+e+1,y+e+2,0xF9B6); } // blush
}
template<class Surface> void mouthAt(Surface& s,int x,int y,int z,const Look& k,Mood mood) {
  if(z<6) return;
  uint16_t c=k.dark;
  if(mood==MOOD_EXCITED||mood==MOOD_CHATTY) { s.oval(x,y+1,max(1,z/6),max(1,z/7),0x0841); return; }
  switch(k.mouth) {
    case 0: s.rect(x-1,y+1,3,1,c); s.pixel(x-2,y,c); s.pixel(x+2,y,c); break;
    case 1: s.oval(x,y+1,1,1,c); break;
    case 2: s.rect(x-2,y,5,1,c); s.pixel(x+1,y+1,0xFFFF); break;
    default: s.pixel(x-1,y,c); s.pixel(x,y+1,c); s.pixel(x+1,y,c); break;
  }
}
// Draw one character centred on x,y with radius z (3..24).
template<class Surface> void drawCharacter(Surface& s,int x,int y,int z,const Look& k,float t,uint32_t id,Mood mood,bool selected,bool floating) {
  float speed=mood==MOOD_EXCITED?2.6f:mood==MOOD_SLEEPY?.5f:1.2f;
  int bob=(int)(sinf(t*speed*2+id%31)*(floating?2.2f:1.2f)*(z>=8?1:.6f));
  if(mood==MOOD_EXCITED) bob-=abs((int)(sinf(t*6+id)*2.5f));
  int shadowY=y+z+(floating?4:2);
  s.oval(x,shadowY,max(2,z*3/4),max(1,z/5),mix565(k.main,0x0803,6));
  y+=bob;
  if(selected) { int r=z+4+(int)(sinf(t*4)*1.5f); s.brackets(x-r,y-r,2*r+1,2*r+1,0x07FF,max(3,r/2)); s.brackets(x-r-1,y-r-1,2*r+3,2*r+3,0xF81A,2); }
  if(z<5) { s.oval(x,y,z,z,k.main); s.pixel(x-1,y-1,0x0841); s.pixel(x+1,y-1,0x0841); if(k.shiny) s.pixel(x+z,y-z,0xFFFF); return; }
  int step=(int)(sinf(t*3*speed+id%17)*1.6f);
  switch(k.body) {
    case BODY_TOWER: {
      int w=z, h=z;
      int antennas=1+(id%3);
      for(int a=0;a<antennas;a++) { int ax=x-w+3+a*(2*w-6)/max(1,antennas-1); if(antennas==1) ax=x; s.line(ax,y-h,ax+(a-1),y-h-z/2-2,k.dark); bool lit=((int)(t*3)+a)%3==0; s.oval(ax+(a-1),y-h-z/2-3,1,1,lit?0xFFE0:k.accent); }
      s.rect(x-w/2-1,y+h-1,3,3+step,k.dark); s.rect(x+w/2-1,y+h-1,3,3-step,k.dark);
      s.rect(x-w,y-h+2,2*w+1,2*h-2,k.dark); s.rect(x-w+1,y-h+1,2*w-1,2*h-2,k.main); s.rect(x-w+1,y-h+1,2*w-1,2,k.light);
      for(int l=0;l<3;l++) s.pixel(x-w+3+l*2,y+h-4,((int)(t*5)+l)%3?0x07E0:0x0320);
      eyesAt(s,x,y-z/4,z,k,t,id,mood); mouthAt(s,x,y+z/4,z,k,mood); break;
    }
    case BODY_GHOST: {
      s.oval(x,y-z/4,z,z*3/4,k.main); s.rect(x-z,y-z/4,2*z+1,z,k.main);
      for(int b=0;b<4;b++) { int bx=x-z+b*z/2+z/4, by=y+z*3/4+(int)(sinf(t*4+b+id)*1.5f); s.oval(bx,by,z/4+1,2,k.main); }
      s.oval(x-z/3,y-z*2/3,z/4,z/6+1,k.light);
      eyesAt(s,x,y-z/4,z,k,t,id,mood); mouthAt(s,x,y+z/5,z,k,mood); break;
    }
    case BODY_BUG: {
      for(int l=-1;l<=1;l++) { s.line(x-z+1,y+l*z/3,x-z-3,y+l*z/3+2+step*l,k.dark); s.line(x+z-1,y+l*z/3,x+z+3,y+l*z/3+2-step*l,k.dark); }
      s.line(x-z/3,y-z+1,x-z/2-2,y-z-4,k.dark); s.line(x+z/3,y-z+1,x+z/2+2,y-z-4,k.dark);
      s.oval(x-z/2-2,y-z-4,1,1,k.accent); s.oval(x+z/2+2,y-z-4,1,1,k.accent);
      s.oval(x,y,z,z*4/5,k.dark); s.oval(x,y-1,z-1,z*4/5-1,k.main); s.rect(x,y-z*4/5+2,1,z*8/5-3,k.dark);
      for(int d=0;d<3;d++) s.oval(x+((d&1)?z/2:-z/2),y-z/4+d*z/4,1,1,k.dark);
      eyesAt(s,x,y-z/3,z,k,t,id,mood); break;
    }
    case BODY_BIRD: {
      int flap=(int)(sinf(t*(floating?9:5)+id)*z/3);
      s.triangle(x-z+1,y-1,x-z-z/2-2,y-2-flap,x-z+2,y+z/2,k.dark); s.triangle(x+z-1,y-1,x+z+z/2+2,y-2-flap,x+z-2,y+z/2,k.dark);
      s.oval(x,y,z,z*9/10,k.main); s.oval(x,y+z/3,z*2/3,z/2,k.light);
      s.triangle(x-2,y,x+2,y,x,y+3,0xFE60);
      s.line(x,y-z,x-2,y-z-3,k.dark); s.line(x,y-z,x+1,y-z-4,k.dark);
      eyesAt(s,x,y-z/3,z,k,t,id,mood); break;
    }
    case BODY_FISH: {
      int wag=(int)(sinf(t*6+id)*z/3);
      s.triangle(x-z+2,y,x-z-z/2-1,y-z/2+wag,x-z-z/2-1,y+z/2+wag,k.dark);
      s.triangle(x-z/3,y-z*2/3+1,x+z/3,y-z*2/3+1,x,y-z-3,k.dark);
      s.oval(x,y,z,z*2/3,k.main); s.oval(x+z/4,y+z/4,z/2,z/4,k.light);
      eyesAt(s,x+z/3,y-z/5,z*3/4,k,t,id,mood); mouthAt(s,x+z*2/3,y+z/5,z,k,mood); break;
    }
    case BODY_CAT: {
      s.triangle(x-z+1,y-z/3,x-z/3,y-z+1,x-z+2,y-z-z/2,k.dark); s.triangle(x+z-1,y-z/3,x+z/3,y-z+1,x+z-2,y-z-z/2,k.dark);
      s.rect(x-z/2-1,y+z-2,3,3+step,k.dark); s.rect(x+z/2-1,y+z-2,3,3-step,k.dark);
      s.oval(x,y,z,z*4/5+1,k.main); s.oval(x,y+z/3,z/2,z/3,k.light);
      s.line(x-z/3-2,y+z/5,x-z-2,y+z/8,k.light); s.line(x+z/3+2,y+z/5,x+z+2,y+z/8,k.light);
      eyesAt(s,x,y-z/5,z,k,t,id,mood); mouthAt(s,x,y+z/4,z,k,mood); break;
    }
    case BODY_JELLY: {
      for(int l=0;l<4;l++) { int lx=x-z*3/4+l*z/2; int wv=(int)(sinf(t*3+l+id)*2); s.line(lx,y+z/3,lx+wv,y+z+3,k.dark); s.line(lx+1,y+z/3,lx+1+wv,y+z+2,k.light); }
      s.oval(x,y-z/6,z,z*2/3,k.main); s.rect(x-z,y-z/6,2*z+1,z/3+1,k.main); s.oval(x-z/3,y-z/2,z/3,z/6,k.light);
      eyesAt(s,x,y-z/6,z,k,t,id,mood); mouthAt(s,x,y+z/5,z,k,mood); break;
    }
    case BODY_ROBOT: {
      s.line(x,y-z,x,y-z-4,k.dark); s.oval(x,y-z-5,1,1,((int)(t*2))%2?0xF800:k.accent);
      s.rect(x-z/2-1,y+z-1,3,3+step,k.dark); s.rect(x+z/2-1,y+z-1,3,3-step,k.dark);
      s.rect(x-z,y-z,2*z+1,2*z,k.dark); s.rect(x-z+1,y-z+1,2*z-1,2*z-2,k.main);
      s.rect(x-z+3,y-z+3,2*z-5,z,0x10A2); // face screen
      eyesAt(s,x,y-z/2+2,z,k,t,id,mood);
      if(z>=8) for(int b=0;b<3;b++) s.pixel(x-2+b*2,y+z/2+1,((int)(t*4)+b)%3?k.accent:k.light);
      break;
    }
    case BODY_TURTLE: {
      s.oval(x+z,y+z/5,z/3+1,z/3,k.light); // head
      s.rect(x-z*2/3,y+z/3,3,3+step,k.dark); s.rect(x+z/3,y+z/3,3,3-step,k.dark);
      s.oval(x,y,z,z*2/3,k.dark); s.oval(x,y-1,z-1,z*2/3-1,k.main);
      for(int d=-1;d<=1;d++) s.oval(x+d*z/2,y-z/5,max(1,z/5),max(1,z/6),k.light);
      if(z>=7){ s.pixel(x+z+1,y+z/6-1,0x0841); if(mood!=MOOD_SLEEPY) s.pixel(x+z+2,y+z/6-1,0xFFFF); }
      break;
    }
    case BODY_CRYSTAL: {
      int glow=(int)(sinf(t*3+id)*2);
      s.triangle(x,y-z-2-glow,x-z,y,x+z,y,k.light); s.triangle(x-z,y,x+z,y,x,y+z+1,k.main);
      s.triangle(x,y-z-2-glow,x,y,x+z,y,k.main); s.triangle(x,y,x+z,y,x,y+z+1,k.dark);
      eyesAt(s,x,y-z/5,z*4/5,k,t,id,mood); break;
    }
    case BODY_SLIME: {
      int squash=(int)(sinf(t*4*speed+id)*z/6);
      s.oval(x,y+z/5,z+squash,z*3/4-squash,k.dark); s.oval(x,y+z/5-1,z+squash-1,z*3/4-squash-1,k.main);
      s.oval(x-z/3,y-z/4,z/4,z/6+1,k.light); s.oval(x+z/2,y+z/3,1,1,k.light);
      eyesAt(s,x,y,z,k,t,id,mood); mouthAt(s,x,y+z/3,z,k,mood); break;
    }
    default: { // blob
      s.rect(x-z/2-1,y+z-2,3,3+step,k.dark); s.rect(x+z/2-1,y+z-2,3,3-step,k.dark);
      s.oval(x,y,z,z*7/8,k.dark); s.oval(x,y-1,z-1,z*7/8-1,k.main); s.oval(x-z/3,y-z/2,z/4,z/7+1,k.light);
      eyesAt(s,x,y-z/5,z,k,t,id,mood); mouthAt(s,x,y+z/4,z,k,mood); break;
    }
  }
  // Pattern and accessories ride on top.
  if(z>=8 && k.body!=BODY_ROBOT && k.body!=BODY_CRYSTAL && k.body!=BODY_TOWER) {
    if(k.pattern==1) for(int d=0;d<3;d++) s.pixel(x-z/2+d*z/2,y+z/2,k.dark);
    if(k.pattern==2) s.rect(x-z+3,y+z/2-1,2*z-5,1,k.accent);
  }
  int top=y-z-(k.body==BODY_TOWER||k.body==BODY_ROBOT?1:0);
  if(z>=7) switch(k.hat) {
    case 1: s.rect(x-3,top-3,7,3,0xFEA0); s.pixel(x-3,top-4,0xFEA0); s.pixel(x,top-5,0xFEA0); s.pixel(x+3,top-4,0xFEA0); s.pixel(x,top-3,0xF800); break;
    case 2: s.triangle(x-4,top-3,x,top-1,x-4,top+1,0xF8B2); s.triangle(x+4,top-3,x,top-1,x+4,top+1,0xF8B2); break;
    case 3: s.oval(x,top,4,2,k.accent); s.rect(x,top+1,6,1,k.accent); break;
    case 4: s.line(x,top,x,top-4,0x2E05); s.oval(x+2,top-4,2,1,0x47E8); break;
  }
  if(k.shiny) { int sp=((int)(t*6+id))%8; s.pixel(x-z-2+sp,y-z+sp/2,0xFFFF); s.pixel(x+z-sp,y-z-2+sp,0xFFFF); }
  // Mood bubbles.
  if(mood==MOOD_SLEEPY && z>=6) { int zz=((int)(t*2))%3; s.text(x+z,y-z-6-zz*2,"z",0xBDF7); }
  if(mood==MOOD_EXCITED && z>=6) s.text(x+z,y-z-6,"!",0xFFE0);
  if(mood==MOOD_LEAVING && z>=7) s.oval(x+z-1,y-z/2,1,2,0x5D1F);
  if(mood==MOOD_CHATTY && z>=6) { s.rect(x+z-1,y-z-6,9,6,0xFFFF); s.pixel(x+z,y-z,0xFFFF); s.rect(x+z+1,y-z-4,1,1,0x0841); s.rect(x+z+3,y-z-4,1,1,0x0841); s.rect(x+z+5,y-z-4,1,1,0x0841); }
}

// ---------------------------------------------------------------- chrome
uint16_t rarityColor(uint8_t r) { static const uint16_t c[4]={0xB5FF,0x3FE6,0x07FF,0xF81A}; return c[r&3]; }
void hud(const String& left,const String& right) {
  lcd.shade(0,0,128,12,2); lcd.rect(0,11,128,1,PINK); lcd.rect(0,12,40,1,CYAN);
  lcd.text(3,2,left,CYAN); lcd.text(4,2,left,CYAN); lcd.text(125-lcd.textWidth(right),2,right,HOTPINK);
}
void footer(int y) { lcd.shade(0,y,128,128-y,2); lcd.rect(0,y,128,1,DIMPINK); lcd.rect(88,y,40,1,CYAN); }
void wrapText(int x,int y,int lines,const String& s,uint16_t c) {
  int maxChars=(128-x)/6; String rest=s;
  for(int l=0;l<lines && rest.length();l++) {
    int cut=rest.length()<=(unsigned)maxChars?rest.length():rest.lastIndexOf(' ',maxChars); if(cut<=0) cut=min((int)rest.length(),maxChars);
    lcd.text(x,y+l*9,rest.substring(0,cut),c); rest=rest.substring(cut); rest.trim();
  }
}
void statBar(int x,int y,const char* label,int v,uint16_t c) {
  lcd.text(x,y,label,MUTED); lcd.rect(x+20,y+2,40,4,0x1004); for(int s2=0;s2<v*40/99;s2+=3) lcd.rect(x+20+s2,y+2,2,4,c); lcd.text(x+64,y,String(v),0xFFFF);
}
void sparkline(int x,int y,int w,int h,const BoardInhabitant& n,uint16_t c) {
  lcd.rect(x,y,w,h,PANEL); lcd.frame(x,y,w,h,DIMPINK);
  for(int j=0;j<n.historyCount;j++){int v=constrain((int)n.history[(n.historyHead+16-n.historyCount+j)%16]+100,0,70)*h/70;lcd.rect(x+1+j*(w-2)/16,y+h-v,max(1,(w-2)/16-1),v,c);}
}
const char* closeness(int rssi) { return rssi>-45?"right here":rssi>-60?"very near":rssi>-72?"same room":rssi>-84?"nearby":"far away"; }

// ---------------------------------------------------------------- backdrop
void groundAt(float camX,float camY,float zoom,float t) {
  lcd.clear(BG);
  const float cell=48; int cx0=(int)floorf((camX-64/zoom)/cell)-1, cx1=(int)floorf((camX+64/zoom)/cell)+1, cy0=(int)floorf((camY-64/zoom)/cell)-1, cy1=(int)floorf((camY+64/zoom)/cell)+1;
  // Neon street grid; a pulse of light travels along it.
  int pulse=(int)(t*60)%96;
  for(int gx=cx0;gx<=cx1;gx++){ int x=64+(gx*cell-camX)*zoom; if(x>=0&&x<128) lcd.rect(x,0,1,128,(gx&3)==0?GRID_HI:GRID); }
  for(int gy=cy0;gy<=cy1;gy++){ int y=64+(gy*cell-camY)*zoom; if(y>=0&&y<128) { lcd.rect(0,y,128,1,(gy&3)==0?GRID_HI:GRID); if(zoom>.4f) lcd.rect(pulse+(gy&1)*30-16,y,6,1,CYAN); } }
  if(cx1-cx0>14||cy1-cy0>14) return;
  for(int gx=cx0;gx<=cx1;gx++) for(int gy=cy0;gy<=cy1;gy++) {
    uint32_t h=(uint32_t)(gx*73856093)^(uint32_t)(gy*19349663); h^=h>>13; h*=0x5bd1e995; h^=h>>15;
    float wx=gx*cell+6+(h%36), wy=gy*cell+6+((h>>8)%36);
    int x=64+(wx-camX)*zoom, y=64+(wy-camY)*zoom, z=max(1,(int)(3*zoom));
    if(x<-14||x>142||y<-20||y>142) continue;
    bool flick=((int)(t*7+h)%23)!=0;
    switch((h>>16)%12) {
      case 0: // holo pylon
        lcd.rect(x,y-4*z,1,4*z,DIMCYAN); lcd.oval(x,y-4*z,z,z,flick?CYAN:TEAL); lcd.oval(x,y,z+1,z/2+1,DIMCYAN); break;
      case 1: case 2: { // neon sign
        uint16_t c=(h>>24)&1?PINK:CYAN; lcd.frame(x-2*z,y-3*z,4*z+1,2*z+1,flick?c:DIM);
        if(z>=2) lcd.rect(x-z,y-2*z,2*z+1,1,flick?c:DIM); break; }
      case 3: // data cube
        lcd.line(x,y-2*z,x+2*z,y,PURPLE); lcd.line(x+2*z,y,x,y+2*z,PURPLE); lcd.line(x,y+2*z,x-2*z,y,PURPLE); lcd.line(x-2*z,y,x,y-2*z,PURPLE);
        if(flick) lcd.pixel(x,y,YELLOW); break;
      case 4: // rain puddle with neon reflection
        lcd.oval(x,y,4*z,z+1,0x0807); lcd.rect(x-2*z,y,3*z,1,(h>>20)&1?DIMPINK:DIMCYAN); break;
      case 5: { // steam vent
        lcd.rect(x-z,y,2*z+1,z,DIM); int puff=(int)(t*10+h)%(6*z+1); lcd.pixel(x,y-puff,0x4A49); lcd.pixel(x+1,y-puff-2,0x3186); break; }
      case 6: lcd.rect(x-z,y-z,2*z+1,2*z+1,0x1828); lcd.frame(x-z,y-z,2*z+1,2*z+1,0x3011); break; // crate
      default: if(flick&&zoom>.6f) lcd.pixel(x,y,0x2008); break;
    }
  }
}
// ---------------------------------------------------------------- wilds
void boardDraw(int index,uint32_t now,float t);
void drawWilds(int index,uint32_t now,float t,float dt) {
  if(!boardFollow&&boardCount&&uint32_t(now-boardTourAt)>9000){boardChoose((index+1)%boardCount);index=boardIndex();}
  float elapsed=(now-boardTourAt)*.001f;
  float baseZoom=boardFollow?1.05f:(elapsed<2?.38f:elapsed<4?.6f:1.f), targetZoom=constrain(baseZoom*userZoom,.18f,3.2f), ease=1-expf(-dt*2.2f);
  if(index>=0){WorldPoint p=livePoint(boardRows[index],t,now);boardX+=(p.x-boardX)*ease;boardY+=(p.y-(6/max(.3f,boardZoom))-boardY)*ease;}
  boardZoom+=(targetZoom-boardZoom)*ease;
  groundAt(boardX,boardY,boardZoom,t);
  // Depth sort by y so nearer characters overlap farther ones.
  static int16_t order[112]; static float ys[112]; static int16_t xs[112];
  int shown=0; WorldPoint focusAt={64,64};
  if(index>=0){WorldPoint p=livePoint(boardRows[index],t,now);focusAt={64+(p.x-boardX)*boardZoom,64+(p.y-boardY)*boardZoom};}
  for(int i=0;i<boardCount;i++){
    WorldPoint p=livePoint(boardRows[i],t,now); float x=64+(p.x-boardX)*boardZoom,y=64+(p.y-boardY)*boardZoom;
    int z=max(3,(int)((7+constrain(boardRows[i].rssi+95,0,55)*.11f)*boardZoom));
    if(i!=index&&index>=0){auto clear=worldClearance({x,y},focusAt,(13*boardZoom+z)*1.5f+4,boardRows[i].id);x=clear.x;y=clear.y;}
    if(x+z+6<0||x-z-6>127||y+z+6<12||y-z-8>110){
      if(boardFollow&&i%4==0){auto edge=worldEdgeMarker({x,y});lcd.rect((int)edge.x-1,(int)edge.y-1,3,3,speciesOf(boardRows[i]).color);}
      continue;
    }
    order[shown]=i; ys[shown]=y; xs[shown]=(int16_t)x; shown++;
  }
  for(int a=1;a<shown;a++){int o=order[a];float yv=ys[a];int16_t xv=xs[a];int b=a;while(b&&ys[b-1]>yv){order[b]=order[b-1];ys[b]=ys[b-1];xs[b]=xs[b-1];b--;}order[b]=o;ys[b]=yv;xs[b]=xv;}
  static uint32_t pulseCheck=0; bool checkPulses=uint32_t(now-pulseCheck)>1000; if(checkPulses) pulseCheck=now;
  for(int a=0;a<shown;a++){
    auto &n=boardRows[order[a]]; Home &h=homeFor(n,now);
    if(checkPulses){PacketGlance g=packetGlance(n);if(h.lastCount&&g.count>=h.lastCount+(n.ble?6:25))h.pulseAt=now;h.lastCount=g.count;}
    int z=max(3,(int)((7+constrain(n.rssi+95,0,55)*.11f)*boardZoom));
    int x=xs[a], y=(int)ys[a];
    if(h.pulseAt&&uint32_t(now-h.pulseAt)<600){int r=z+3+(now-h.pulseAt)/40;lcd.circle(x,y,r,mix565(n.ble?PURPLE:CYAN,BG,(now-h.pulseAt)/80));}
    Look k=lookOf(n); Mood m=moodOf(n,now,h.pulseAt);
    drawCharacter(lcd,x,y,z,k,t,n.id,m,order[a]==index,n.ble);
    if(order[a]==index&&boardZoom>.45f){String nick=nickOf(n);int w=lcd.textWidth(nick);int lx=constrain(x-w/2,1,127-w),ly=max(14,y-z-15);lcd.label(lx,ly,nick,0xFFFF,PANEL);lcd.rect(lx,ly+9,w,1,PINK);}
  }
  hud(boardFollow?">FOLLOW":">TOUR",String(boardCount)+" ONLINE");
  if((int32_t)(zoomHintUntil-now)>0){String z=String((int)(userZoom*100))+"%";lcd.label(64-lcd.textWidth(z)/2,16,"ZOOM "+z,YELLOW,PANEL);}
  footer(108);
  if(index>=0){
    auto &n=boardRows[index]; const auto& sp=speciesOf(n);
    lcd.text(2,110,nickOf(n).substring(0,21),rarityColor(sp.rarity));
    int bars=constrain((n.rssi+100)/12,0,5); for(int b=0;b<5;b++) lcd.rect(100+b*5,125-b*2-2,4,b*2+2,b<bars?CYAN:DIMPINK);
    lcd.text(2,119,String(sp.name).substring(0,16),MUTED);
  } else { lcd.text(3,110,"SCANNING THE GRID...",CYAN); lcd.text(3,119,"Hold OK: menu",MUTED); }
}

// ---------------------------------------------------------------- radar
float radarAngle(uint32_t id) { return (id%3600)*0.0017453f; }
float radarRadius(int rssi) { return constrain((-32-rssi)*.78f,5.f,47.f); }
void drawRadar(int index,uint32_t now,float t) {
  lcd.clear(BG); const int cx=64,cy=61;
  for(int r:{12,27,43}) { lcd.circle(cx,cy,r,r==43?DIMPINK:GRID); }
  lcd.line(cx-47,cy,cx+47,cy,GRID); lcd.line(cx,cy-47,cx,cy+47,GRID);
  float sweep=fmodf(t*1.6f,6.2832f);
  for(int k=0;k<14;k++){float a=sweep-k*.05f;lcd.line(cx,cy,cx+cosf(a)*47,cy+sinf(a)*47,k<2?CYAN:mix565(TEAL,BG,k*8/14));}
  lcd.text(cx+14,cy-10,"-50",DIMPINK); lcd.text(cx+29,cy-10,"-70",DIMPINK);
  for(int i=0;i<boardCount;i++){
    auto &n=boardRows[i]; homeFor(n,now); float a=radarAngle(n.id), r=radarRadius(n.rssi);
    int x=cx+cosf(a)*r, y=cy+sinf(a)*r; float diff=fmodf(sweep-a+12.566f,6.2832f);
    bool lit=diff<.8f; Look k=lookOf(n);
    if(i==index) drawCharacter(lcd,x,y,6,k,t,n.id,moodOf(n,now,0),true,n.ble);
    else if(lit) { lcd.oval(x,y,2,2,k.main); lcd.circle(x,y,4,mix565(k.main,BG,4)); lcd.pixel(x,y,0xFFFF); }
    else lcd.oval(x,y,1,1,mix565(k.main,0x0000,5));
  }
  drawCharacter(lcd,cx,cy,4,Look{BODY_ROBOT,0,0,0,0,PINK,0x5005,0xFBFF,CYAN,false,0},t,1,MOOD_CALM,false,false);
  hud(">RADAR",String(boardCount)+" BLIPS");
  footer(108);
  if(index>=0){auto &n=boardRows[index];lcd.text(2,110,nickOf(n).substring(0,21),rarityColor(speciesOf(n).rarity));lcd.text(2,119,String(n.rssi)+"dBm "+closeness(n.rssi),CYAN);}
  else lcd.text(2,114,"NO SIGNAL ON SCOPE",MUTED);
}
int radarStep(int index,int dir) { // step through blips sorted by signal strength
  int best=-1; int cur=index>=0?boardRows[index].rssi:(dir>0?1000:-1000); uint32_t curId=index>=0?boardRows[index].id:0;
  for(int i=0;i<boardCount;i++){ if(i==index) continue; int r=boardRows[i].rssi; bool after=dir>0?(r<cur||(r==cur&&boardRows[i].id>curId)):(r>cur||(r==cur&&boardRows[i].id<curId)); if(!after) continue;
    if(best<0) { best=i; continue; } int b=boardRows[best].rssi; if(dir>0?(r>b||(r==b&&boardRows[i].id<boardRows[best].id)):(r<b||(r==b&&boardRows[i].id>boardRows[best].id))) best=i; }
  if(best<0) { // wrap
    for(int i=0;i<boardCount;i++){ if(best<0){best=i;continue;} int r=boardRows[i].rssi,b=boardRows[best].rssi; if(dir>0?r>b:r<b) best=i; }
  }
  return best;
}

// ---------------------------------------------------------------- card
void drawCard(int index,uint32_t now,float t) {
  lcd.clear(BG);
  for(int y=0;y<128;y+=6) lcd.rect(0,y,128,1,0x1004);
  if(index<0){hud(">CARD","");lcd.centered(48,"Signal drifted away",0xFFFF);lcd.centered(64,"<> browse others",0xBDF7);return;}
  auto &n=boardRows[index]; const auto& sp=speciesOf(n); Look k=lookOf(n); Stats st=statsOf(n); uint16_t rc=k.shiny?YELLOW:rarityColor(sp.rarity);
  lcd.frame(1,1,126,126,mix565(rc,BG,5)); lcd.brackets(0,0,128,128,rc,10);
  if(cardPage==0){
    lcd.rect(4,4,120,10,mix565(rc,BG,5)); lcd.rect(4,13,120,1,rc); lcd.text(6,5,nickOf(n).substring(0,19),0xFFFF);
    lcd.rect(5,17,44,46,PANEL); for(int gy=20;gy<63;gy+=6) lcd.rect(5,gy,44,1,GRID); lcd.brackets(5,17,44,46,rc,4);
    drawCharacter(lcd,27,38,13,k,t,n.id,moodOf(n,now,0),false,n.ble);
    lcd.text(53,18,String(sp.name).substring(0,12),rc);
    String r=RARITY_NAMES[sp.rarity]; lcd.text(53,28,r,rc);
    for(int s=0;s<=sp.rarity;s++) lcd.text(53+s*6,37,"*",0xFFE0);
    lcd.text(53,46,"LV "+String(st.level),0xFFFF); lcd.text(53,55,String("HP ")+st.hp,0x07E8);
    if(k.shiny) lcd.label(6,56,"SHINY!",0xFFE0,0x8200);
    statBar(5,67,"POW",st.pow,PINK); statBar(5,76,"SPD",st.spd,CYAN); statBar(5,85,"DEF",st.def,PURPLE); statBar(5,94,"LCK",st.luck,YELLOW);
    lcd.text(5,105,String(personality(n.id).name)+" / "+moodName(moodOf(n,now,0)),MUTED);
    lcd.text(5,116,"OK:more  <>:browse",DIM);
  } else {
    lcd.text(5,5,realName(n).substring(0,19),0xFFFF);
    lcd.text(5,14,n.address,MUTED);
    String line1,line2;
    if(n.ble){ const char* c=companyName(n.company); line1=c?String(c):(n.company>=0?"Company 0x"+String(n.company,HEX):"No company ID"); const char* sl=serviceLabel(n.service); line2=sl?String(sl):(n.randomAddr?"Rotating address":"Fixed address"); }
    else { static const char* sec[]={"Open","WEP","WPA","WPA2","WPA/2","Enterprise","WPA3","WPA2/3","?","OWE"}; line1="Ch "+String(n.channel)+" "+sec[n.auth<10?n.auth:8]; line2=String(n.extra&8?"Wi-Fi 6 ":(n.extra&4)?"Wi-Fi 4 ":"")+(n.extra&32?"40MHz ":"")+(n.extra&16?"WPS":""); if(!line2.length()) line2="Classic 802.11"; }
    lcd.text(5,24,line1.substring(0,20),CYAN); lcd.text(5,33,line2.substring(0,20),CYAN);
    PacketGlance g=packetGlance(n);
    lcd.text(5,42,"Met "+String((now-n.first)/1000)+"s  RX "+String(g.count),YELLOW);
    sparkline(5,51,118,14,n,PINK);
    wrapText(5,68,4,String("\"")+personality(n.id).quote+"\" "+sp.blurb,0xDEFB);
    lcd.text(5,116,String(n.rssi)+"dBm "+closeness(n.rssi),MUTED);
  }
}

// ---------------------------------------------------------------- hunt
struct Hunt { bool mystery=false; String key; uint32_t started=0,lastSeen=0,wonAt=0,trendAt=0; float smooth=-100,trendFrom=-100; int goal=-50,start=-100; bool won=false; int trend=0; } hunt;
// Prefer a target that is far enough away to be a real walk, unless the
// player picked one on purpose. Returns the index to hunt.
int huntPick(int index) {
  int best=-1; uint32_t r=esp_random();
  for(int k=0;k<boardCount;k++){ int i=(k+r)%boardCount; auto &n=boardRows[i]; if(n.rssi<=-62&&n.rssi>=-86&&uint32_t(millis()-n.seen)<8000){ best=i; break; } }
  return best>=0?best:index;
}
void huntBegin(int index) {
  hunt=Hunt{};
  if(index<0) return;
  auto &n=boardRows[index]; hunt.key=boardSelected; hunt.started=millis(); hunt.smooth=hunt.trendFrom=hunt.start=n.rssi; hunt.lastSeen=n.seen; hunt.trendAt=millis();
  int standard=n.ble?-50:-42; hunt.goal=hunt.start>=standard-5?min(-28,hunt.start+9):standard;
  worldHunting=true;
  if(!n.ble){ wifiFocus=n.address; wifiFocusChannel=n.channel; nextScan=millis(); }
}
void huntEnd() { if(worldHunting){ worldHunting=false; wifiFocus=""; wifiFocusChannel=0; } ledOff(); }
void drawHunt(int index,uint32_t now,float t) {
  lcd.clear(BG);
  for(int y=70;y<128;y+=8) lcd.rect(0,y,128,1,GRID); for(int x=-64;x<192;x+=16) lcd.line(64+(x-64)/4,70,x,127,GRID);
  if(index<0||hunt.key!=boardSelected){ if(index>=0) huntBegin(index); else { hud(">HUNT",""); lcd.centered(50,"PICK A TARGET FIRST",CYAN); ledOff(); return; } }
  auto &n=boardRows[index];
  if(n.seen!=hunt.lastSeen){ hunt.lastSeen=n.seen; hunt.smooth+=(n.rssi-hunt.smooth)*.45f; }
  if(uint32_t(now-hunt.trendAt)>2500){ float d=hunt.smooth-hunt.trendFrom; hunt.trend=d>2.5f?1:d<-2.5f?-1:0; hunt.trendFrom=hunt.smooth; hunt.trendAt=now; }
  float heat=constrain((hunt.smooth+95)/(hunt.goal+95.f),0.f,1.f);
  bool lost=uint32_t(now-n.seen)>12000;
  if(!hunt.won&&!lost&&hunt.smooth>=hunt.goal){ hunt.won=true; hunt.wonAt=now; uint32_t ms=now-hunt.started; dex.huntsWon++; if(!dex.huntBestMs||ms<dex.huntBestMs) dex.huntBestMs=ms; dexDirty=true; }
  uint16_t hot=heat>.85f?RED:heat>.6f?PINK:heat>.35f?YELLOW:heat>.15f?CYAN:0x441F;
  // Rings pulse faster as you warm up.
  float rate=1+heat*5; for(int r=0;r<3;r++){int rad=(int)fmodf(t*rate*14+r*16,48);lcd.circle(64,58,rad,mix565(hot,BG,min(8,rad/6)));}
  Look k=lookOf(n);
  if(hunt.mystery&&!hunt.won){ k.main=0x1806; k.dark=0x0803; k.light=mix565(hot,BG,4); k.accent=hot; k.hat=0; k.shiny=false; }
  drawCharacter(lcd,64,58,6+(int)(heat*12),k,t,n.id,hunt.won?MOOD_EXCITED:lost?MOOD_SLEEPY:moodOf(n,now,0),false,n.ble);
  uint32_t ms=(hunt.won?hunt.wonAt:now)-hunt.started;
  hud(">HUNT",String(ms/60000)+":"+(((ms/1000)%60)<10?"0":"")+String((ms/1000)%60));
  lcd.label(2,15,hunt.mystery&&!hunt.won?String("MYSTERY SIGNAL"):nickOf(n).substring(0,20),hunt.mystery&&!hunt.won?PINK:rarityColor(speciesOf(n).rarity),PANEL);
  if(hunt.mystery&&!hunt.won) lcd.text(2,25,n.ble?"BLE: walk to find it":"WiFi: walk to find it",MUTED);
  if(hunt.won) lcd.text(2,25,String(speciesOf(n).name).substring(0,20),MUTED);
  const char* word=hunt.won?"FOUND IT!":lost?"LOST...":heat>.85f?"BURNING!":heat>.6f?"HOT":heat>.35f?"WARM":heat>.15f?"COOL":"FREEZING";
  lcd.text(64-lcd.textWidth(word,2)/2+1,83,word,mix565(hot,BG,5),2); lcd.text(64-lcd.textWidth(word,2)/2,82,word,hot,2);
  if(!hunt.won&&!lost) lcd.centered(99,hunt.trend>0?"warmer ^":hunt.trend<0?"colder v":"steady -",hunt.trend>0?ORANGE:hunt.trend<0?CYAN:MUTED);
  lcd.rect(4,110,120,6,0x1004); for(int s2=0;s2<(int)(heat*120);s2+=4) lcd.rect(4+s2,110,3,6,hot); lcd.rect(4+117,108,2,10,0xFFFF);
  lcd.text(4,119,String((int)hunt.smooth)+"/"+String(hunt.goal)+"dBm",MUTED);
  if(dex.huntBestMs) lcd.text(84,119,"Best "+String(dex.huntBestMs/1000)+"s",DIM);
  if(hunt.won){ for(int c=0;c<18;c++){ uint32_t h=c*2654435761u; int x=(h>>8)%128, y=(int)fmodf((h>>16)%128+t*40,128); lcd.rect(x,y,2,2,hueColor(h)); } }
  // LED: blue (cold) through red (hot); blinks faster when close, rainbow on a win.
  if(hunt.won) { uint16_t c=hueColor((now/120)%12); ledSet(((c>>11)&31)>>1,((c>>5)&63)>>2,(c&31)>>1); }
  else if(lost) ledSet(0,0,1);
  else { bool on=fmodf(t*(1+heat*7),1.f)<.5f; ledSet(on?(uint8_t)(heat*18):0,on?(uint8_t)((1-fabsf(heat-.5f)*2)*6):0,on?(uint8_t)((1-heat)*14):0); }
}

// ---------------------------------------------------------------- battle
struct Fighter { String key,nick; uint32_t id; Stats st; int hp=0,maxHp=0; bool guard=false,specialUsed=false; uint8_t species; Look look; bool ble; };
struct Battle { int phase=0; Fighter me,foe; String log1,log2; uint32_t at=0; int shakeMe=0,shakeFoe=0; int foeIndex=-1; int turn=0; } battle;
const char* specialMove(uint8_t body) { static const char* m[BODY_COUNT]={"Big Bounce","Channel Hop","Hidden SSID","Packet Swarm","Air Time","Wave Splash","Pair Pounce","Static Sting","Firmware Zap","Shell Encrypt","Beacon Beam","Noise Ooze"}; return m[body<BODY_COUNT?body:0]; }
Fighter fighterFrom(const BoardInhabitant& n) { Fighter f; f.key=String(n.ble?"b":"w")+n.address; f.nick=nickOf(n); f.id=n.id; f.st=statsOf(n); f.maxHp=f.hp=f.st.hp; f.species=n.species; f.look=lookOf(n); f.ble=n.ble; return f; }
int battleRoll(int n) { return n>0?(int)(esp_random()%n):0; }
void battleSetup(int index) {
  battle=Battle{};
  if(index<0||boardCount<2) return;
  int foe=(index+1+battleRoll(boardCount-1))%boardCount; if(foe==index) foe=(index+1)%boardCount;
  battle.me=fighterFrom(boardRows[index]); battle.foe=fighterFrom(boardRows[foe]); battle.foeIndex=foe; battle.phase=0;
  battle.log1="VS "+battle.foe.nick; battle.log2="L/R:rival OK:fight";
}
// move: 0 attack, 1 special, 2 guard. Returns a log line.
String battleMove(Fighter& a,Fighter& d,int move,int& shake) {
  if(move==2){ int heal=4+a.st.def/12; a.hp=min(a.maxHp,a.hp+heal); a.guard=true; return a.nick.substring(0,10)+" guards +"+String(heal); }
  int dmg; String name;
  if(move==1){ a.specialUsed=true; name=specialMove(SPECIES[a.species].body); if(battleRoll(100)<25-a.st.luck/6) return a.nick.substring(0,9)+" missed!"; dmg=14+a.st.spd/5+battleRoll(6); }
  else { name=a.ble?"Advert Zap":"Beacon Blast"; dmg=7+a.st.pow/7+battleRoll(4+a.st.luck/12); }
  if(battleRoll(100)<a.st.luck/8){ dmg=dmg*3/2; name+=" CRIT"; }
  if(d.guard){ dmg/=2; d.guard=false; }
  d.hp=max(0,d.hp-dmg); shake=6; return name.substring(0,14)+" -"+String(dmg);
}
void battleTurn(int myMove) {
  if(battle.phase!=1) return;
  if(myMove==1&&battle.me.specialUsed) myMove=0;
  int roll=battleRoll(100), foeMove=(roll<15&&!battle.foe.specialUsed)?1:(roll<40&&battle.foe.hp<battle.foe.maxHp*2/3)?2:0;
  bool meFirst=battle.me.st.spd+battleRoll(20)>=battle.foe.st.spd+battleRoll(20);
  Fighter &first=meFirst?battle.me:battle.foe, &second=meFirst?battle.foe:battle.me;
  int &shakeSecond=meFirst?battle.shakeFoe:battle.shakeMe, &shakeFirst=meFirst?battle.shakeMe:battle.shakeFoe;
  battle.log1=battleMove(first,second,meFirst?myMove:foeMove,shakeSecond);
  battle.log2=second.hp>0?battleMove(second,first,meFirst?foeMove:myMove,shakeFirst):"";
  battle.turn++; battle.at=millis();
  if(battle.me.hp<=0||battle.foe.hp<=0){ battle.phase=2; bool won=battle.foe.hp<=0; if(won) dex.battlesWon++; else dex.battlesLost++; dexDirty=true; battle.log2=won?"You win! OK:again":"Defeated! OK:again"; }
}
void drawFighter(int x,int y,Fighter& f,float t,int& shake,bool flip) {
  int sx=shake?((shake&1)?2:-2):0; if(shake) shake--;
  drawCharacter(lcd,x+sx,y,11,f.look,t,f.id,f.hp<=0?MOOD_SLEEPY:f.hp<f.maxHp/3?MOOD_LEAVING:MOOD_CALM,false,f.ble);
  (void)flip;
}
void drawBattle(int index,uint32_t now,float t) {
  lcd.clear(BG);
  for(int y=58;y<100;y+=7) lcd.rect(0,y,128,1,GRID);
  lcd.oval(32,92,24,6,0x2008); lcd.circle(32,92,24,PINK); lcd.oval(96,50,24,6,0x2008); lcd.circle(96,50,24,CYAN);
  if(index<0||boardCount<2){ hud(">BATTLE",""); lcd.centered(50,"NEED TWO FIGHTERS",PINK); lcd.centered(62,"Wait for more pals",MUTED); return; }
  if(battle.me.key!=boardSelected||!battle.me.maxHp) battleSetup(index);
  if(battle.phase==0&&battle.foeIndex>=0&&battle.foeIndex<boardCount){ battle.foe=fighterFrom(boardRows[battle.foeIndex]); }
  drawFighter(32,80,battle.me,t,battle.shakeMe,false); drawFighter(96,38,battle.foe,t,battle.shakeFoe,true);
  auto bar=[&](int x,int y,Fighter& f){ lcd.text(x,y,f.nick.substring(0,10),0xFFFF); lcd.rect(x,y+9,56,4,0x1004); int w=f.maxHp?f.hp*56/f.maxHp:0; uint16_t hc=f.hp>f.maxHp/2?GREEN:f.hp>f.maxHp/5?YELLOW:RED; for(int s2=0;s2<w;s2+=3) lcd.rect(x+s2,y+9,2,4,hc); };
  bar(2,14,battle.foe); bar(68,64,battle.me);
  hud(">BATTLE",battle.phase==1?"Turn "+String(battle.turn+1):battle.phase==2?"Done":"Ready?");
  footer(100);
  lcd.text(2,102,battle.log1.substring(0,21),YELLOW); lcd.text(2,111,battle.log2.substring(0,21),TEXT);
  if(battle.phase==1&&uint32_t(now-battle.at)>600) lcd.text(2,120,String("<Hit OK:")+(battle.me.specialUsed?"--- ":"Spcl ")+"Guard>",CYAN);
}

// ---------------------------------------------------------------- dex
void drawDex(uint32_t now,float t) {
  lcd.clear(BG);
  int found=dexSpeciesFound(); hud(">RADIO-DEX",String(found)+"/"+String((int)SPECIES_COUNT));
  if(dexPage==1){
    lcd.text(4,18,"Pals met:   "+String(dex.met),0xFFFF); lcd.text(4,30,"Species:    "+String(found)+"/"+String((int)SPECIES_COUNT),0xFFFF);
    lcd.text(4,42,"Shinies:    "+String(dex.shinies),0xFFE0); lcd.text(4,54,"Battles W/L "+String(dex.battlesWon)+"/"+String(dex.battlesLost),0x07FF);
    lcd.text(4,66,"Hunts won:  "+String(dex.huntsWon),0xFD20); lcd.text(4,78,"Best hunt:  "+(dex.huntBestMs?String(dex.huntBestMs/1000.f,1)+"s":String("-")),0xFD20);
    lcd.text(4,96,"Addresses that rotate",0x8410); lcd.text(4,105,"count as new pals.",0x8410); lcd.text(4,118,"OK: species list",0x8410); return;
  }
  dexIndex=(dexIndex%SPECIES_COUNT+SPECIES_COUNT)%SPECIES_COUNT;
  int first=constrain(dexIndex-2,0,SPECIES_COUNT-6);
  for(int r=0;r<6;r++){ int i=first+r; const auto& s=SPECIES[i]; bool known=dex.speciesCount[i]>0; int y=15+r*10;
    if(i==dexIndex) { lcd.rect(0,y-1,128,10,0x3009); lcd.rect(0,y-1,2,10,CYAN); }
    lcd.text(4,y,known?String(s.name).substring(0,15):String("?? ENCRYPTED ??"),known?rarityColor(s.rarity):DIM);
    if(known) lcd.text(104,y,"x"+String(min(999,(int)dex.speciesCount[i])),MUTED);
  }
  const auto& s=SPECIES[dexIndex]; bool known=dex.speciesCount[dexIndex]>0;
  footer(76);
  BoardInhabitant fake={}; fake.id=dexIndex*7919u+13; fake.species=dexIndex; fake.ble=dexIndex>=SP_WISP;
  Look k=lookOf(fake); if(!known){ k.main=0x2008; k.dark=0x1004; k.light=0x5010; k.accent=PINK; k.hat=0; }
  drawCharacter(lcd,16,96,9,k,t,fake.id,MOOD_CALM,false,fake.ble);
  lcd.text(32,79,RARITY_NAMES[s.rarity],rarityColor(s.rarity));
  if(known){ lcd.text(32,88,String(s.kind).substring(0,16),MUTED); wrapText(32,97,3,s.blurb,TEXT); }
  else wrapText(32,90,3,String("Not met yet. Hint: ")+s.kind,DIM);
}

// ---------------------------------------------------------------- menu
const char* menuLabel(int i) {
  static String scan; static String radios; static String names;
  switch(i){
    case 0: return "Wilds: follow"; case 1: return "Wilds: tour"; case 2: return "Radar"; case 3: return "Character card";
    case 4: return "Hunt it! (walk)"; case 5: return "Battle!"; case 6: return "Radio-dex";
    case 7: scan=String("Sweep: ")+SWEEP_NAMES[worldSettings.sweep%3]; return scan.c_str();
    case 8: radios=String("Radios: ")+(worldSettings.together?"together":"take turns"); return radios.c_str();
    case 9: names=String("BLE names: ")+(worldSettings.bleActive?"ask":"listen"); return names.c_str();
    default: return "Exit to Home";
  }
}
constexpr int MENU_ITEMS=11;
void saveWorldSettings() { prefs.putBytes("world",&worldSettings,sizeof(worldSettings)); }
void loadWorldSettings() { if(prefs.getBytesLength("world")==sizeof(worldSettings)) prefs.getBytes("world",&worldSettings,sizeof(worldSettings)); worldSettings.sweep%=3; }
void drawMenu(uint32_t now,float t) {
  lcd.shade(0,0,128,128,2);
  lcd.rect(8,6,112,116,PANEL); lcd.frame(8,6,112,116,DIMPINK); lcd.brackets(6,4,116,120,CYAN,8);
  lcd.text(14,10,"RADIO//WORLD",PINK); lcd.text(15,10,"RADIO//WORLD",PINK); lcd.rect(14,19,100,1,DIMCYAN);
  int first=constrain(menuIndex-4,0,MENU_ITEMS-9);
  for(int r=0;r<9;r++){ int i=first+r; int y=22+r*10; if(i==menuIndex){ lcd.rect(10,y-1,108,10,0x3009); lcd.rect(10,y-1,2,10,CYAN); lcd.text(13,y,">",YELLOW); }
    lcd.text(19,y,String(menuLabel(i)).substring(0,16),i==menuIndex?0xFFFF:MUTED); }
  lcd.text(12,113,"OK pick  Hold:home",DIM);
}
void enterView(WorldView v,int index) {
  if(worldView==WV_HUNT&&v!=WV_HUNT) huntEnd();
  if(v==WV_CARD&&worldView!=WV_CARD&&worldView!=WV_MENU) cardReturn=worldView;
  if(v==WV_CARD) cardPage=0;
  if(v==WV_HUNT) huntBegin(index);
  if(v==WV_BATTLE) battleSetup(index);
  worldView=v; boardCard=v==WV_CARD;
}
void menuChoose(int index) {
  switch(menuIndex){
    case 0: boardFollow=true; enterView(WV_WILDS,index); break;
    case 1: boardFollow=false; boardTourAt=millis(); enterView(WV_WILDS,index); break;
    case 2: enterView(WV_RADAR,index); break;
    case 3: cardReturn=WV_WILDS; enterView(WV_CARD,index); break;
    case 4: { int pick=huntPick(index); if(pick>=0&&pick!=index){ boardChoose(pick); index=pick; } enterView(WV_HUNT,index); hunt.mystery=true; break; }
    case 5: enterView(WV_BATTLE,index); break;
    case 6: dexPage=0; enterView(WV_DEX,index); break;
    case 7: worldSettings.sweep=(worldSettings.sweep+1)%3; saveWorldSettings(); return;
    case 8: worldSettings.together=!worldSettings.together; saveWorldSettings(); changeMode(WORLD); worldView=WV_MENU; return;
    case 9: worldSettings.bleActive=!worldSettings.bleActive; saveWorldSettings(); return;
    default: huntEnd(); saveDex(); changeMode(HOME); return;
  }
}

// ---------------------------------------------------------------- input
void boardWorldButton(int b) {
  collectBoardWorld(); int i=boardIndex();
  switch(worldView){
    case WV_MENU: if(b==1) menuChoose(i); else menuIndex=(menuIndex+(b==0?MENU_ITEMS-1:1))%MENU_ITEMS; break;
    case WV_RADAR: if(b==1){ if(i<0&&boardCount) boardChoose(0); enterView(WV_CARD,i); } else { int n=radarStep(i,b==0?-1:1); if(n>=0) boardChoose(n); } break;
    case WV_CARD: if(b==1){ if(cardPage==0) cardPage=1; else { if(cardReturn==WV_WILDS){ boardFollow=false; boardTourAt=millis(); } enterView(cardReturn,i); } } else { boardChoose(i<0?0:i+(b==0?-1:1)); cardPage=0; } break;
    case WV_HUNT: if(b==1){ int pick=huntPick(i); if(pick>=0&&pick!=i) boardChoose(pick); collectBoardWorld(); huntBegin(boardIndex()); hunt.mystery=true; } else { boardChoose(i<0?0:i+(b==0?-1:1)); collectBoardWorld(); huntBegin(boardIndex()); } break;
    case WV_BATTLE:
      if(battle.phase==0){ if(b==1&&battle.foeIndex>=0){ battle.phase=1; battle.log1="Fight!"; battle.log2=""; battle.at=millis(); } else if(boardCount>1){ int f=battle.foeIndex; do f=(f+(b==0?boardCount-1:1))%boardCount; while(f==i); battle.foeIndex=f; battle.foe=fighterFrom(boardRows[f]); battle.log1="VS "+battle.foe.nick; } }
      else if(battle.phase==1){ if(uint32_t(millis()-battle.at)>600) battleTurn(b==0?0:b==1?1:2); }
      else battleSetup(i);
      break;
    case WV_DEX: if(b==1) dexPage^=1; else dexIndex+=b==0?-1:1; break;
    default: // wilds
      if(b==1){ if(i<0) boardChoose(0); if(!boardFollow){ boardFollow=true; } else { enterView(WV_CARD,i); } boardTourAt=millis(); }
      else { boardChoose(i<0?0:i+(b==0?-1:1)); boardFollow=true; }
  }
  if(boardCount&&(worldView==WV_WILDS||worldView==WV_RADAR||worldView==WV_CARD)) publishBoardSelection();
  nextDraw=0;
}
// Long press: middle opens the world menu (or exits from it); outer buttons zoom
// the wilds and repeat while held.
void boardWorldHold(int b) {
  if(b==1){ if(worldView==WV_MENU){ huntEnd(); saveDex(); changeMode(HOME); return; } menuIndex=worldView==WV_RADAR?2:worldView==WV_HUNT?4:worldView==WV_BATTLE?5:worldView==WV_DEX?6:boardFollow?0:1; if(worldView==WV_HUNT) huntEnd(); worldView=WV_MENU; nextDraw=0; return; }
  if(worldView==WV_WILDS){ userZoom=constrain(userZoom*(b==0?1/1.18f:1.18f),.35f,3.f); zoomHintUntil=millis()+1200; nextDraw=0; }
  else if(worldView==WV_DEX) dexIndex+=b==0?-3:3;
  else if(worldView==WV_RADAR||worldView==WV_CARD) boardWorldButton(b);
}
void boardSelectFromPhone(int found) { boardChoose(found); boardFollow=true; if(worldView==WV_MENU||worldView==WV_DEX||worldView==WV_CARD) enterView(WV_WILDS,found); }

// ---------------------------------------------------------------- frame
void drawBoardWorld(){
  collectBoardWorld(); uint32_t now=millis(); float t=now*.001f,dt=boardLastAt?min(.25f,(now-boardLastAt)*.001f):.03f; boardLastAt=now;
  int index=boardIndex();
  if(index<0&&boardCount&&worldView!=WV_HUNT&&worldView!=WV_CARD){boardChoose(0);index=0;if(worldView==WV_WILDS)boardFollow=false;}
  if(ledFlashUntil&&(int32_t)(now-ledFlashUntil)>=0&&worldView!=WV_HUNT){ ledFlashUntil=0; ledOff(); }
  switch(worldView){
    case WV_RADAR: drawRadar(index,now,t); break;
    case WV_CARD: drawCard(index,now,t); break;
    case WV_HUNT: drawHunt(index,now,t); break;
    case WV_BATTLE: drawBattle(index,now,t); break;
    case WV_DEX: drawDex(now,t); break;
    case WV_MENU: drawWilds(index,now,t,dt); drawMenu(now,t); break;
    default: drawWilds(index,now,t,dt);
  }
  lcd.scanlines(); if(worldView!=WV_MENU) lcd.glitch(now);
  lcd.show();
}
void worldLeave() { huntEnd(); ledOff(); saveDex(); if(worldView==WV_MENU) worldView=WV_WILDS; }
