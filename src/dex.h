#pragma once
// Radio-dex: a small persistent collection of species and characters met,
// plus game records. Stored on LittleFS as one fixed-size binary record.
// Characters are remembered by a 32-bit address hash only, never the address.
#include "species.h"

struct DexRecord {
  uint32_t magic=0x44455831, version=1;
  uint16_t speciesCount[64]={};
  uint32_t met=0, battlesWon=0, battlesLost=0, huntsWon=0, huntBestMs=0, shinies=0;
  uint16_t ringHead=0, ringCount=0;
  uint32_t ring[768]={};
};
DexRecord dex;
bool dexDirty=false, dexLoaded=false;
uint32_t dexSavedAt=0;
const char* DEX_PATH="/dex.bin";

void loadDex() {
  if(!storageReady) return;
  File f=LittleFS.open(DEX_PATH,"r");
  if(f && f.size()==sizeof(DexRecord)) {
    DexRecord loaded; if(f.read((uint8_t*)&loaded,sizeof(loaded))==sizeof(loaded) && loaded.magic==0x44455831 && loaded.version==1) dex=loaded;
  }
  if(f) f.close();
  dex.ringHead%=768; if(dex.ringCount>768) dex.ringCount=768;
  dexLoaded=true;
}
bool saveDex() {
  if(!storageReady || !dexDirty) return false;
  File f=LittleFS.open("/dex.tmp","w"); if(!f) return false;
  size_t n=f.write((const uint8_t*)&dex,sizeof(dex)); f.close();
  if(n!=sizeof(dex) || !LittleFS.rename("/dex.tmp",DEX_PATH)) return false;
  dexDirty=false; dexSavedAt=millis(); return true;
}
// Returns true the first time a character (address hash) is met.
bool dexNotice(uint32_t id,uint8_t species,bool isShiny) {
  if(!dexLoaded) loadDex();
  for(int i=0;i<dex.ringCount;i++) if(dex.ring[i]==id) return false;
  dex.ring[dex.ringHead]=id; dex.ringHead=(dex.ringHead+1)%768; if(dex.ringCount<768) dex.ringCount++;
  dex.met++; if(species<64 && dex.speciesCount[species]<65535) dex.speciesCount[species]++;
  if(isShiny) dex.shinies++;
  dexDirty=true; return true;
}
int dexSpeciesFound() { int n=0; for(int i=0;i<SPECIES_COUNT;i++) if(dex.speciesCount[i]) n++; return n; }
void dexMaintain() { if(dexDirty && uint32_t(millis()-dexSavedAt)>120000) saveDex(); }
String dexJson() {
  String out="{\"met\":"+String(dex.met)+",\"found\":"+String(dexSpeciesFound())+",\"total\":"+String((int)SPECIES_COUNT)+",\"won\":"+String(dex.battlesWon)+",\"lost\":"+String(dex.battlesLost)+
    ",\"hunts\":"+String(dex.huntsWon)+",\"huntBestMs\":"+String(dex.huntBestMs)+",\"shinies\":"+String(dex.shinies)+",\"species\":[";
  for(int i=0;i<SPECIES_COUNT;i++) {
    if(i) out+=',';
    const auto& s=SPECIES[i];
    out+="{\"key\":\""+String(s.key)+"\",\"name\":"+json(s.name)+",\"kind\":"+json(s.kind)+",\"blurb\":"+json(s.blurb)+",\"rarity\":"+String(s.rarity)+",\"count\":"+String(dex.speciesCount[i])+"}";
  }
  return out+"]}";
}
