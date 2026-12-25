#pragma once
#include <LittleFS.h>

struct NetworkProfile { char name[33]={},ssid[33]={},password[64]={}; uint8_t used=0; };
struct Favorite { char label[33]={},address[18]={}; uint8_t used=0; };
NetworkProfile profiles[8];
Favorite favorites[8];
int activeProfile=0;
bool storageReady=false;
String bootSession;

void saveProfile(int slot) { String key="net"+String(slot); prefs.putBytes(key.c_str(),&profiles[slot],sizeof(NetworkProfile)); }
void saveFavorite(int slot) { String key="fav"+String(slot); prefs.putBytes(key.c_str(),&favorites[slot],sizeof(Favorite)); }
void beginStorage() {
  for(int i=0;i<8;i++) {
    String key="net"+String(i); if(prefs.getBytesLength(key.c_str())==sizeof(NetworkProfile)) prefs.getBytes(key.c_str(),&profiles[i],sizeof(NetworkProfile));
    profiles[i].name[32]=0; profiles[i].ssid[32]=0; profiles[i].password[63]=0;
    key="fav"+String(i); if(prefs.getBytesLength(key.c_str())==sizeof(Favorite)) prefs.getBytes(key.c_str(),&favorites[i],sizeof(Favorite));
    favorites[i].label[32]=0; favorites[i].address[17]=0;
  }
  if(!profiles[0].used && prefs.getString("ssid","").length()) {
    strlcpy(profiles[0].name,"Saved uplink",33); strlcpy(profiles[0].ssid,prefs.getString("ssid","").c_str(),33);
    strlcpy(profiles[0].password,prefs.getString("pass","").c_str(),64); profiles[0].used=1; saveProfile(0);
    prefs.remove("ssid"); prefs.remove("pass");
  }
  activeProfile=constrain((int)prefs.getUChar("profile",0),0,7);
  // First use initializes only this firmware's LittleFS partition. Later mount
  // failures are reported without formatting saved notes or journal entries.
  storageReady=LittleFS.begin(!prefs.getBool("fsinit",false));
  if(storageReady) prefs.putBool("fsinit",true);
  bootSession=String(esp_random(),HEX)+String(esp_random(),HEX);
  Serial.printf("TRAVEL storage=%d profiles=%d session=%s\n",storageReady,profiles[activeProfile].used,bootSession.c_str());
}
bool atomicText(const char* path,const String& text) {
  if(!storageReady || text.length()>16384) return false;
  String temporary=String(path)+".tmp";
  File f=LittleFS.open(temporary,"w"); if(!f) return false;
  size_t n=f.print(text); f.flush(); f.close();
  return n==text.length() && LittleFS.rename(temporary,path);
}
bool storeNote(const String& text) { return atomicText("/notes.txt",text); }
bool appendRecord(const char* path,const char* previous,const String& record,size_t limit) {
  if(!storageReady || record.length()>32768 || record.length()+1>limit) return false;
  File f=LittleFS.open(path,"r"); size_t size=f?f.size():0; f.close();
  if(size+record.length()+1>limit) {
    LittleFS.remove(previous);
    if(!LittleFS.rename(path,previous)) return false;
  }
  f=LittleFS.open(path,"a"); if(!f) return false;
  bool ok=f.print(record)==record.length(); ok=f.print('\n')==1 && ok; f.flush(); f.close(); return ok;
}
bool appendJournal(const String& record) { return appendRecord("/journal.jsonl","/journal-previous.jsonl",record,131072); }
bool storageSelfTest() {
  bool files=atomicText("/selftest.txt","first") && atomicText("/selftest.txt","Scotland test: 42");
  File file=LittleFS.open("/selftest.txt","r"); files=files && file && file.readString()=="Scotland test: 42"; file.close(); LittleFS.remove("/selftest.txt");
  NetworkProfile test; strlcpy(test.name,"Persistence test",33); strlcpy(test.ssid,"not-a-real-network",33); test.used=1;
  bool nvs=prefs.putBytes("selftest",&test,sizeof(test))==sizeof(test);
  NetworkProfile copy; nvs=prefs.getBytes("selftest",&copy,sizeof(copy))==sizeof(copy) && nvs && !memcmp(&test,&copy,sizeof(test)); prefs.remove("selftest");
  LittleFS.remove("/selfjournal"); LittleFS.remove("/selfprevious");
  bool journal=appendRecord("/selfjournal","/selfprevious","one",7) && appendRecord("/selfjournal","/selfprevious","two",7) && appendRecord("/selfjournal","/selfprevious","three",7);
  file=LittleFS.open("/selfjournal","r"); journal=file && file.readString()=="three\n" && journal; file.close();
  file=LittleFS.open("/selfprevious","r"); journal=file && file.readString()=="two\n" && journal; file.close(); LittleFS.remove("/selfjournal"); LittleFS.remove("/selfprevious");
  Serial.printf("STORAGE TEST atomic-notes=%d profile-roundtrip=%d journal-rotation=%d\n",files,nvs,journal); return files&&nvs&&journal;
}
int favoriteSlot(const char* address) { for(int i=0;i<8;i++) if(favorites[i].used && !strcmp(favorites[i].address,address)) return i; return -1; }
