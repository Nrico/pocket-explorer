#pragma once
// Radio World species: playful characters derived from observed radio clues.
// Everything here is a guess from what a device advertises about itself
// (network names, company IDs, service UUIDs, appearance values). Nothing is
// verified. Portable C++ so tests/species_test.cpp can exercise it on a host.
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <cctype>
#include "travel_logic.h"

enum Body : uint8_t { BODY_BLOB, BODY_TOWER, BODY_GHOST, BODY_BUG, BODY_BIRD, BODY_FISH, BODY_CAT, BODY_JELLY, BODY_ROBOT, BODY_TURTLE, BODY_CRYSTAL, BODY_SLIME, BODY_COUNT };
enum Rarity : uint8_t { COMMON, UNCOMMON, RARE, LEGENDARY };

struct SpeciesInfo {
  const char* key;      // stable id for the phone page
  const char* name;     // character species name
  const char* kind;     // what the radio clue suggests (a guess)
  const char* blurb;    // a fun fact for the character card
  uint8_t rarity, body;
  uint16_t color;       // RGB565 base colour; individuals shift it
};

enum SpeciesId : uint8_t {
  SP_ROUTER, SP_ECHO, SP_HOTSPOT, SP_PRINTER, SP_SCREEN_W, SP_GIZMO, SP_ROAD_W, SP_COMMONS, SP_OWL, SP_GHOST,
  SP_OPEN, SP_KNIGHT, SP_BADGE, SP_FOSSIL, SP_DRONE,
  SP_WISP, SP_ORCHARD, SP_PODS, SP_SEEKER, SP_LIGHTHOUSE, SP_WINDOW, SP_SPARROW, SP_FALCON, SP_TORTOISE, SP_GECKO,
  SP_BAT, SP_MOTH, SP_TICKTOCK, SP_BUNNY, SP_CRAB, SP_HARE, SP_PEBBLE, SP_KRAKEN, SP_WHEELIE, SP_SPINNY, SP_DOLPHIN,
  SP_CHATTER, SP_DRAGON, SP_TOAD, SP_ELF, SP_NEWT, SP_GLIDER, SP_SNAIL, SP_KEYKEEPER, SP_BLIP,
  SPECIES_COUNT
};

static const SpeciesInfo SPECIES[SPECIES_COUNT]={
  {"router","Router Golem","Home Wi-Fi router","Guards a home network. Beacons about ten times a second, all day long.",COMMON,BODY_TOWER,0x4E99},
  {"echo","Echo Twin","Extra network from one router","A second voice from the same box: guest or mesh networks share hardware.",UNCOMMON,BODY_GHOST,0x9E7F},
  {"hotspot","Pocket Phoenix","Phone or travel hotspot","A phone sharing its data. It rises, then vanishes when its owner leaves.",UNCOMMON,BODY_BIRD,0xFC66},
  {"printer","Printer Imp","Printer (Wi-Fi Direct)","Printers shout 'DIRECT-' so laptops can find them with no router.",RARE,BODY_ROBOT,0xB5B6},
  {"screen","Screen Sprite","TV or streaming stick","Lives behind the sofa and dreams in 4K.",UNCOMMON,BODY_ROBOT,0x5AFF},
  {"gizmo","Gizmo Gremlin","Smart-home gadget","Plugs, bulbs and cameras: tiny computers that never sleep.",UNCOMMON,BODY_BUG,0x87E0},
  {"roadw","Road Runner","Car Wi-Fi","A car with its own hotspot. Fast, and usually parked.",RARE,BODY_TURTLE,0xFD20},
  {"commons","Commons Caterpillar","Public or guest Wi-Fi","Shared by everyone. Often wants you to click 'I agree'.",COMMON,BODY_SLIME,0x7FE8},
  {"owl","Eduroam Owl","Campus roaming network","One login works at thousands of universities around the world.",RARE,BODY_BIRD,0xA534},
  {"ghost","Hidden Ghost","Hidden-name network","It hides its name, but its beacons still give it away.",UNCOMMON,BODY_GHOST,0xC67F},
  {"open","Open-Door Ogre","Open (no password) network","No lock on the door. Anyone nearby can hear its traffic.",UNCOMMON,BODY_BLOB,0xFEA0},
  {"knight","WPA3 Knight","WPA3-secured network","Wears the newest armour: WPA3 resists password guessing.",RARE,BODY_TOWER,0xFFE6},
  {"badge","Badge Beetle","Enterprise network","Wants a username, not just a password. Office dweller.",UNCOMMON,BODY_BUG,0x3D7F},
  {"fossil","WEP Fossil","WEP-secured network","WEP was cracked in 2001. A living fossil!",LEGENDARY,BODY_TURTLE,0xA44A},
  {"drone","Sky Drone","Drone or action camera","Flies or films, and beams video back to a phone.",LEGENDARY,BODY_BIRD,0xF81F},
  {"wisp","Address Wisp","Anonymous advertiser","Changes its address every few minutes so it can't be followed.",COMMON,BODY_GHOST,0xBDF7},
  {"orchard","Orchard Sprite","Apple device","iPhones, iPads and Macs whisper 'nearby' messages to their friends.",COMMON,BODY_BLOB,0xE71C},
  {"pods","Pod Pixie","Apple earbuds case","Earbuds announce their battery when the case opens.",RARE,BODY_JELLY,0xFFFF},
  {"seeker","Seeker Bug","Find My item or lost device","Pings the Find My network so its owner can find it.",RARE,BODY_BUG,0xFFDF},
  {"lighthouse","Lighthouse","iBeacon","A fixed beacon. Apps use it to know which room you're in.",UNCOMMON,BODY_CRYSTAL,0x07FF},
  {"window","Window Wyrm","Windows PC","Windows PCs beacon so your phone can link up.",UNCOMMON,BODY_ROBOT,0x041F},
  {"sparrow","Swift Sparrow","Swift Pair accessory","Pops up on Windows: 'New device found, connect?'",RARE,BODY_BIRD,0x05FF},
  {"falcon","Fast Falcon","Fast Pair accessory","Android's one-tap pairing. Usually earbuds or a speaker.",UNCOMMON,BODY_BIRD,0x4F3F},
  {"tortoise","Tile Tortoise","Tile tracker","A tracker on keys or a bag. Slow, steady, always there.",RARE,BODY_TURTLE,0x2DCB},
  {"gecko","Galaxy Gecko","Samsung SmartTag (likely)","Samsung's tracker, which finds lost things through nearby Galaxy phones.",RARE,BODY_CAT,0x867F},
  {"bat","Beacon Bat","Eddystone beacon","Google's beacon format. Some send temperature and battery.",RARE,BODY_BIRD,0x8010},
  {"moth","Guardian Moth","Exposure-notification phone","A health-alert beacon from a phone that still runs it.",RARE,BODY_BUG,0xFF73},
  {"ticktock","Tick-Tock","Watch or fitness band","Counts steps and minutes, and taps a wrist politely.",RARE,BODY_ROBOT,0x9FF3},
  {"bunny","Bass Bunny","Headphones or speaker","Hops between devices with a pocket full of music.",UNCOMMON,BODY_CAT,0xF8B2},
  {"crab","Clicky Crab","Keyboard, mouse or controller","Says it's a human-interface device: clicks, taps and buttons.",UNCOMMON,BODY_BUG,0xFB20},
  {"hare","Heartbeat Hare","Heart-rate or health sensor","Advertises a health service. Its 'heart' is a claim, not a measurement.",LEGENDARY,BODY_CAT,0xF800},
  {"pebble","Weather Pebble","Environment sensor","Watches temperature and humidity, and reports by radio.",RARE,BODY_SLIME,0x6E7F},
  {"kraken","Couch Kraken","TV or streaming remote","Remotes and TVs that speak Bluetooth. Lives in the cushions.",UNCOMMON,BODY_JELLY,0x7A1F},
  {"wheelie","Wheelie","Car (Bluetooth)","A car looking for a phone to pair with. Vroom.",RARE,BODY_TURTLE,0xFB00},
  {"spinny","Spinny","Fitness machine or bike sensor","Cadence, power or treadmill data. Always on the move.",RARE,BODY_FISH,0x47E0},
  {"dolphin","Cyber Dolphin","Flipper-style gadget","A hacker's multi-tool pet. Very rare in the wild!",LEGENDARY,BODY_FISH,0xFD60},
  {"chatter","Chatterbox","Phone","A phone advertising itself. Probably in a pocket nearby.",COMMON,BODY_BLOB,0x5D9F},
  {"dragon","Desk Dragon","Laptop or computer","Sleeps on desks and hoards files.",UNCOMMON,BODY_CRYSTAL,0xA2BF},
  {"toad","Tinker Toad","Maker board (ESP32, nRF...)","A cousin of this Pocket! Made by tinkerers.",RARE,BODY_SLIME,0x2FE5},
  {"elf","Echo Elf","Amazon device","Waits for its name to be called.",UNCOMMON,BODY_JELLY,0x2E7F},
  {"newt","Nest Newt","Google device","A Google device. Speakers, thermostats and Pixels.",UNCOMMON,BODY_CAT,0x4E5F},
  {"glider","Galaxy Glider","Samsung device","Galaxy phones, buds and watches. Often travels in flocks.",COMMON,BODY_FISH,0x3C1F},
  {"snail","Spark Snail","Device advertising a battery","Advertises a battery service. Charging, slowly.",UNCOMMON,BODY_SLIME,0xFFE0},
  {"keykeeper","Keykeeper","Tag or key finder","A little tag that wants to be found. Rings when you call it.",RARE,BODY_CRYSTAL,0xFE60},
  {"blip","Blip","Named Bluetooth device","Says its name but nothing more. A friendly mystery.",COMMON,BODY_BLOB,0xB71F},
};

inline uint32_t speciesHash(const char* s) { uint32_t h=2166136261u; while(*s) { h^=(uint8_t)*s++; h*=16777619u; } return h; }
inline bool containsNoCase(const char* hay,const char* needle) {
  size_t n=strlen(needle); if(!n) return false;
  for(const char* p=hay;*p;p++) { size_t i=0; while(i<n && p[i] && tolower((unsigned char)p[i])==tolower((unsigned char)needle[i])) i++; if(i==n) return true; }
  return false;
}
inline bool startsNoCase(const char* s,const char* prefix) { while(*prefix) { if(tolower((unsigned char)*s++)!=tolower((unsigned char)*prefix++)) return false; } return true; }
inline bool anyOf(const char* s,const char* const* words) { for(;*words;words++) if(containsNoCase(s,*words)) return true; return false; }

// auth uses Arduino/ESP-IDF wifi_auth_mode_t numbering: 0 open, 1 WEP, 2 WPA,
// 3 WPA2, 4 WPA/WPA2, 5 enterprise, 6 WPA3, 7 WPA2/WPA3, 9 OWE.
inline uint8_t classifyWifi(const char* ssid,int auth,bool locallyAdministered) {
  static const char* const printers[]={"DIRECT-","HP-Print","Canon","EPSON","Brother","OfficeJet","LaserJet",nullptr};
  static const char* const screens[]={"Roku","Chromecast","FireTV","Fire TV","[TV]","Bravia","Vizio","AppleTV","Apple TV","SmartTV",nullptr};
  static const char* const gizmos[]={"ESP_","ESP-","Tasmota","Shelly","SmartLife","Tuya","Wyze","Govee","Sonos","myQ","Ring Setup","Kasa","WLED","Hue",nullptr};
  static const char* const cars[]={"Tesla","CarPlay","MyFord","Chevrolet","Toyota","Honda","Jeep","Uconnect","Subaru","Hyundai","Kia","BMW","Audi","Volvo","Mercedes",nullptr};
  static const char* const phones[]={"iPhone","Android","Galaxy","Pixel","OnePlus","Moto","Redmi","Xiaomi","Hotspot","Mi Phone","'s Phone",nullptr};
  static const char* const commons[]={"guest","free","public","xfinitywifi","attwifi","Starbucks","airport","hotel","library","Boingo","McDonalds","_Guest","Visitor","Cafe",nullptr};
  static const char* const drones[]={"DJI","Mavic","TELLO","GoPro","Parrot","Skydio",nullptr};
  bool hidden=!ssid[0] || !strcmp(ssid,"(hidden)");
  if(auth==1) return SP_FOSSIL;
  if(!hidden) {
    if(anyOf(ssid,drones)) return SP_DRONE;
    if(containsNoCase(ssid,"eduroam")) return SP_OWL;
    if(anyOf(ssid,printers)) return SP_PRINTER;
    if(anyOf(ssid,cars)) return SP_ROAD_W;
    if(anyOf(ssid,screens)) return SP_SCREEN_W;
    if(anyOf(ssid,phones)) return SP_HOTSPOT;
    if(anyOf(ssid,gizmos)) return SP_GIZMO;
    if(anyOf(ssid,commons)) return SP_COMMONS;
  }
  if(auth==5) return SP_BADGE;
  if(auth==6) return SP_KNIGHT;
  if(hidden) return SP_GHOST;
  if(auth==0) return SP_OPEN;
  if(locallyAdministered) return SP_ECHO;
  if(auth==7) return SP_KNIGHT;
  return SP_ROUTER;
}

inline uint8_t classifyBle(const AdvertisementInfo& a,const char* name,bool randomAddress) {
  static const char* const audio[]={"Buds","AirPods","WH-","WF-","Bose","JBL","Beats","Soundcore","Headphone","Speaker","Earbud","LE-","Jabra","Sennheiser","Skullcandy","Marshall","UE BOOM",nullptr};
  static const char* const hid[]={"Keyboard","Mouse","MX ","Controller","Xbox","DualSense","DUALSHOCK","Joy-Con","Pro Controller","Trackpad","Pencil",nullptr};
  static const char* const watches[]={"Watch","Band","Fitbit","Garmin","Amazfit","WHOOP","Charge","Versa","Forerunner","Oura",nullptr};
  static const char* const sensors[]={"GVH","ihoment","Govee","ATC_","LYWSD","Thermo","Hygro","SwitchBot","Inkbird","ThermoPro",nullptr};
  static const char* const screens[]={"[TV]","Fire TV","Roku","Chromecast","Bravia","Remote",nullptr};
  static const char* const cars[]={"Tesla","CarPlay","MyFord","Toyota","Honda","Uconnect","Chevrolet","Hyundai","Kia","BMW","Volvo",nullptr};
  static const char* const phones[]={"iPhone","Galaxy S","Galaxy A","Galaxy Z","Pixel","OnePlus","Android","Moto ","Redmi",nullptr};
  static const char* const computers[]={"MacBook","iMac","LAPTOP-","DESKTOP-","ThinkPad","Surface","Chromebook",nullptr};
  static const char* const makers[]={"ESP32","Arduino","nRF","Pico","micro:bit","Adafruit","Feather","Pocket Travel Remote",nullptr};
  uint16_t svc=a.service16, data=a.serviceData16;
  auto has=[&](uint16_t id){ return svc==id || data==id; };
  if(containsNoCase(name,"Flipper")) return SP_DOLPHIN;
  if(a.company==0x004C) {
    switch(a.vendorType) {
      case 0x02: return SP_LIGHTHOUSE;
      case 0x07: return SP_PODS;
      case 0x12: return SP_SEEKER;
      default: return SP_ORCHARD;
    }
  }
  if(a.company==0x0006) return a.vendorType==0x03?SP_SPARROW:SP_WINDOW;
  if(has(0x180D) || has(0x1810) || has(0x1808) || has(0x1822)) return SP_HARE;
  if(has(0xFD6F)) return SP_MOTH;
  if(has(0xFEAA)) return SP_BAT;
  if(has(0xFEED) || has(0xFEEC) || startsNoCase(name,"Tile")) return SP_TORTOISE;
  if(has(0xFD5A)) return SP_GECKO;
  if(has(0xFE2C)) return SP_FALCON;
  if(has(0x1816) || has(0x1818) || has(0x1826) || has(0x1814)) return SP_SPINNY;
  if(has(0x181A) || has(0x1809) || has(0xFE95) || anyOf(name,sensors)) return SP_PEBBLE;
  if(has(0x1812)) return SP_CRAB;
  int category=a.appearance>=0?(a.appearance>>6):-1;
  switch(category) {
    case 1: return SP_CHATTER;
    case 2: return SP_DRAGON;
    case 3: return SP_TICKTOCK;
    case 5: case 6: return SP_KRAKEN;
    case 8: case 9: return SP_KEYKEEPER;
    case 12: return SP_PEBBLE;
    case 13: case 14: case 16: return SP_HARE;
    case 15: return SP_CRAB;
    case 17: case 18: return SP_SPINNY;
  }
  if(name[0]) {
    if(anyOf(name,cars)) return SP_WHEELIE;
    if(anyOf(name,watches)) return SP_TICKTOCK;
    if(anyOf(name,audio)) return SP_BUNNY;
    if(anyOf(name,hid)) return SP_CRAB;
    if(anyOf(name,screens)) return SP_KRAKEN;
    if(anyOf(name,computers)) return SP_DRAGON;
    if(anyOf(name,makers)) return SP_TOAD;
    if(anyOf(name,phones)) return SP_CHATTER;
  }
  if(has(0x1802)) return SP_KEYKEEPER;
  if(a.company==0x02E5 || a.company==0x0059) return SP_TOAD;
  if(a.company==0x0171 || has(0xFE03)) return SP_ELF;
  if(a.company==0x00E0 || has(0xFE9F) || has(0xFEF3)) return SP_NEWT;
  if(a.company==0x0075) return SP_GLIDER;
  if(a.company==0x009E || a.company==0x012D) return SP_BUNNY;
  if(a.company==0x0087) return SP_TICKTOCK;
  if(has(0x180F)) return SP_SNAIL;
  if(name[0] && strcmp(name,"(unnamed)")) return SP_BLIP;
  return randomAddress?SP_WISP:SP_BLIP;
}

inline const char* companyName(int id) {
  switch(id) {
    case 0x004C: return "Apple"; case 0x0006: return "Microsoft"; case 0x0075: return "Samsung"; case 0x00E0: return "Google";
    case 0x0087: return "Garmin"; case 0x0059: return "Nordic Semi"; case 0x02E5: return "Espressif"; case 0x0171: return "Amazon";
    case 0x009E: return "Bose"; case 0x012D: return "Sony"; case 0x038F: return "Xiaomi"; case 0x0002: return "Intel";
    case 0x000F: return "Broadcom"; case 0x001D: return "Qualcomm"; case 0x01DA: return "Logitech"; case 0x006B: return "Polar";
    case 0x027D: return "Huawei"; case 0x0157: return "Huami"; case 0x0499: return "Ruuvi"; case 0x0001: return "Nokia";
    default: return nullptr;
  }
}

inline const char* serviceLabel(uint16_t id) {
  switch(id) {
    case 0x1802: return "Find-me alert"; case 0x1803: return "Link loss"; case 0x1805: return "Current time";
    case 0x1808: return "Glucose"; case 0x1809: return "Thermometer"; case 0x180A: return "Device information";
    case 0x180D: return "Heart rate"; case 0x180F: return "Battery"; case 0x1810: return "Blood pressure";
    case 0x1812: return "HID controller"; case 0x1814: return "Running speed"; case 0x1816: return "Cycling cadence";
    case 0x1818: return "Cycling power"; case 0x1819: return "Location"; case 0x181A: return "Environmental sensor";
    case 0x181D: return "Weight scale"; case 0x1822: return "Pulse oximeter"; case 0x1826: return "Fitness machine";
    case 0xFEAA: return "Eddystone beacon"; case 0xFE2C: return "Google Fast Pair"; case 0xFD6F: return "Exposure notification";
    case 0xFE95: return "Xiaomi MiBeacon"; case 0xFEED: case 0xFEEC: return "Tile"; case 0xFD5A: return "Samsung tag";
    case 0xFE9F: case 0xFEF3: return "Google"; case 0xFE03: return "Amazon";
    default: return nullptr;
  }
}

static const char* const NICK_A[32]={"Fizzy","Wobbly","Sneaky","Sparkly","Grumpy","Sleepy","Zippy","Bouncy","Fuzzy","Jolly","Quirky","Dizzy","Snazzy","Cosmic","Rusty","Breezy",
  "Pixel","Turbo","Mellow","Plucky","Glitchy","Velvet","Noodle","Crispy","Wiggly","Soggy","Lucky","Spicy","Misty","Tiny","Mighty","Humble"};
static const char* const NICK_B[32]={"Blip","Gizmo","Waffle","Pebble","Doodle","Sprocket","Muffin","Bean","Ziggy","Pip","Tater","Biscuit","Gadget","Nugget","Pickle","Bubbles",
  "Widget","Mochi","Taco","Dumpling","Sprout","Cricket","Bolt","Comet","Pretzel","Squeak","Marble","Button","Fidget","Puddle","Cosmo","Wonton"};
struct Personality { const char* name; const char* quote; };
static const Personality PERSONALITIES[8]={
  {"Shy","Hides behind walls."},{"Chatty","Never stops beaconing."},{"Sleepy","Wakes up now and then."},{"Brave","Shouts across rooms."},
  {"Curious","Peeks at every channel."},{"Grumpy","Fine. Scan me, then."},{"Bubbly","Loves a crowd!"},{"Mysterious","Says little, means a lot."}};
static const char* const RARITY_NAMES[4]={"Common","Uncommon","Rare","Legendary"};

inline void nickname(uint32_t h,char* out,size_t n) {
  h^=h>>15; h*=0x2c1b3c6dU; h^=h>>12;
  const char* a=NICK_A[h%32]; const char* b=NICK_B[(h>>5)%32];
  size_t i=0; for(const char* p=a;*p && i+1<n;p++) out[i++]=*p; if(i+1<n) out[i++]=' '; for(const char* p=b;*p && i+1<n;p++) out[i++]=*p; out[i]=0;
}
inline const Personality& personality(uint32_t h) { return PERSONALITIES[(h>>11)%8]; }
inline bool shiny(uint32_t h) { return ((h>>3)%48)==7; }

// Card stats, 1..99. They are playful readings of observations, not ratings
// of a device.
struct Stats { uint8_t pow,spd,def,luck,level,hp; };
inline int clampStat(int v) { return v<1?1:v>99?99:v; }
inline Stats characterStats(uint32_t h,int rssi,bool ble,int auth,bool randomAddress,uint32_t packetGapMs,uint32_t observedSeconds,uint8_t rarity) {
  Stats s;
  s.pow=clampStat((rssi+100)*99/65);
  if(packetGapMs) { int bits=0; uint32_t g=packetGapMs; while(g>1) { g>>=1; bits++; } s.spd=clampStat(118-bits*7); }
  else s.spd=clampStat(18+int(h%25));
  int def;
  if(!ble) { static const int bySecurity[10]={8,20,40,65,60,85,92,85,50,55}; def=bySecurity[auth>=0&&auth<10?auth:3]; }
  else def=randomAddress?70:35;
  s.def=clampStat(def+int((h>>7)%17)-8);
  s.luck=clampStat(int((h>>13)%100));
  int minutes=int(observedSeconds/60);
  s.level=(uint8_t)(minutes>49?50:1+minutes)+rarity*5;
  s.hp=(uint8_t)(60+s.def/3+s.level/2);
  return s;
}
