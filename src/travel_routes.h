#pragma once
bool macAddress(String& value) {
  if(value.length()!=17) return false;
  for(int i=0;i<17;i++) if(i%3==2 ? value[i]!=':' : !isxdigit((unsigned char)value[i])) return false;
  value.toUpperCase(); return true;
}
String configJson() {
  String out="{\"storage\":"+String(storageReady?"true":"false")+",\"country\":"+json(countryCode)+",\"active\":"+String(activeProfile)+",\"profiles\":[";
  for(int i=0;i<8;i++) {
    if(i) out+=',';
    out+="{\"slot\":"+String(i)+",\"used\":"+(profiles[i].used?"true":"false")+",\"name\":"+json(profiles[i].name)+",\"ssid\":"+json(profiles[i].ssid)+",\"secured\":"+(profiles[i].password[0]?"true":"false")+"}";
  }
  out+="],\"favorites\":[";
  for(int i=0;i<8;i++) { if(i) out+=','; out+="{\"slot\":"+String(i)+",\"used\":"+(favorites[i].used?"true":"false")+",\"label\":"+json(favorites[i].label)+",\"address\":"+json(favorites[i].address)+"}"; }
  return out+"]}";
}
void networkStatus() {
  Diagnostic d=readDiagnostic();
  String out="{\"state\":"+json(connectionName(d.state))+",\"busy\":"+(diagnosticBusy?"true":"false")+",\"age\":"+String(d.at?(millis()-d.at)/1000:0)+
    ",\"gateway\":"+json(WiFi.gatewayIP().toString())+",\"resolver\":"+json(WiFi.dnsIP().toString())+",\"gatewayMs\":"+String(d.gatewayMs)+",\"dnsMs\":"+String(d.dnsMs)+
    ",\"httpCode\":"+String(d.httpCode)+",\"httpMs\":"+String(d.httpMs)+",\"portal\":"+json(d.portal)+",\"session\":"+json(bootSession)+",\"samples\":[";
  int count,head; portENTER_CRITICAL(&diagnosticLock); count=reliabilityCount; head=reliabilityHead; portEXIT_CRITICAL(&diagnosticLock);
  for(int j=0;j<count;j++) {
    ReliabilitySample row; portENTER_CRITICAL(&diagnosticLock); row=reliability[(head+96-count+j)%96]; portEXIT_CRITICAL(&diagnosticLock);
    if(j) out+=',';
    out+="{\"at\":"+String(row.at)+",\"generation\":"+String(row.generation)+",\"rssi\":"+String(row.rssi)+",\"gatewayMs\":"+String(row.gatewayMs)+",\"dnsMs\":"+String(row.dnsMs)+",\"httpMs\":"+String(row.httpMs)+",\"code\":"+String(row.httpCode)+",\"ok\":"+(row.state==ConnectionState::Online?"true":"false")+"}";
  }
  web.send(200,"application/json",out+"]}");
}
void streamSaved(const char* path,const char* type,const char* download=nullptr) {
  if(!storageReady) { web.send(503,"text/plain","Storage unavailable"); return; }
  File file=LittleFS.open(path,"r");
  if(download) web.sendHeader("Content-Disposition",String("attachment; filename=\"")+download+"\"");
  if(!file) { web.send(200,type,""); return; }
  web.streamFile(file,type); file.close();
}
void setupTravelRoutes() {
  web.on("/api/config",HTTP_GET,[]{ web.send(200,"application/json",configJson()); });
  web.on("/api/network",HTTP_GET,networkStatus);
  web.on("/api/check",HTTP_POST,[]{
    if(!authorized()) return;
    if(mode!=ROUTER || WiFi.status()!=WL_CONNECTED) { web.send(409,"text/plain","Connect a travel profile first"); return; }
    startDiagnostic(); web.send(202,"text/plain","Connection check scheduled");
  });
  web.on("/api/profiles",HTTP_POST,[]{
    if(!authorized()) return;
    uint32_t slot;
    if(!number("slot",7,slot)) { web.send(400,"text/plain","Profile slot must be 0-7"); return; }
    String op=web.arg("op");
    if(op=="save") {
      String name=web.arg("name"),ssid=web.arg("ssid"),password=web.arg("password"); name.trim();
      if(web.arg("keepPassword")=="1" && !password.length() && profiles[slot].used && ssid==profiles[slot].ssid) password=profiles[slot].password;
      if(name.length()<1||name.length()>32||ssid.length()<1||ssid.length()>32||password.length()>63||(password.length()>0&&password.length()<8)) { web.send(400,"text/plain","Use a name/SSID up to 32 bytes and an empty or 8-63 byte password"); return; }
      NetworkProfile profile; strlcpy(profile.name,name.c_str(),33); strlcpy(profile.ssid,ssid.c_str(),33); strlcpy(profile.password,password.c_str(),64); profile.used=1;
      profiles[slot]=profile; saveProfile(slot); web.send(200,"text/plain","Profile saved; select Connect when ready"); return;
    }
    if(op=="delete") {
      if(mode==ROUTER && activeProfile==(int)slot) changeMode(HOME);
      profiles[slot]=NetworkProfile{}; saveProfile(slot); web.send(200,"text/plain","Profile deleted"); return;
    }
    if(op=="connect" && profiles[slot].used) { activeProfile=slot; prefs.putUChar("profile",slot); changeMode(ROUTER); web.send(200,"text/plain","Connecting; hotspot channel or address may change. Check the device screen."); return; }
    web.send(400,"text/plain","Choose a saved profile and valid action");
  });
  // Compatibility with the original simple router form.
  web.on("/api/router",HTTP_POST,[]{
    if(!authorized()) return;
    String ssid=web.arg("ssid"), password=web.arg("password");
    if(ssid.length()<1||ssid.length()>32||password.length()>63||(password.length()>0&&password.length()<8)) { web.send(400,"text/plain","Invalid Wi-Fi credentials"); return; }
    auto &p=profiles[activeProfile]; p=NetworkProfile{}; strlcpy(p.name,ssid.c_str(),33); strlcpy(p.ssid,ssid.c_str(),33); strlcpy(p.password,password.c_str(),64); p.used=1; saveProfile(activeProfile);
    changeMode(ROUTER); web.send(200,"text/plain","Connecting saved uplink");
  });
  web.on("/api/forget",HTTP_POST,[]{ if(!authorized()) return; profiles[activeProfile]=NetworkProfile{}; saveProfile(activeProfile); changeMode(HOME); web.send(200,"text/plain","Selected uplink removed"); });
  web.on("/api/focus",HTTP_POST,[]{
    if(!authorized()) return;
    String kind=web.arg("kind"), address=web.arg("address");
    if((kind!="wifi" && kind!="ble") || (address.length() && !macAddress(address))) { web.send(400,"text/plain","Choose wifi/ble and a valid observed address"); return; }
    int index=-1,channel=0;
    if(kind=="wifi") { for(int i=0;i<wifiCount;i++) if(address==wifiRows[i].addr) { index=i; channel=wifiRows[i].channel; } }
    if(kind=="ble") { portENTER_CRITICAL(&bleLock); for(int i=0;i<bleCount;i++) if(address==bleRows[i].addr) index=i; portEXIT_CRITICAL(&bleLock); }
    if(address.length() && index<0 && (kind=="wifi" || favoriteSlot(address.c_str())<0)) { web.send(400,"text/plain","Address not observed or saved"); return; }
    if(kind=="wifi") { wifiFocus=address; wifiFocusChannel=channel; changeMode(WIFI_SCAN); }
    else { bleFocus=address; changeMode(BLE_SCAN); }
    if(index>=0) cursor=index;
    web.send(200,"text/plain",address.length()?"Signal finder selected":"Full explorer selected");
  });
  web.on("/api/favorites",HTTP_POST,[]{
    if(!authorized()) return;
    uint32_t slot; if(!number("slot",7,slot)) { web.send(400,"text/plain","Favorite slot must be 0-7"); return; }
    if(web.arg("op")=="delete") { favorites[slot]=Favorite{}; saveFavorite(slot); web.send(200,"text/plain","Favorite removed"); return; }
    String label=web.arg("label"), address=web.arg("address"); label.trim();
    if(!label.length()||label.length()>32||!macAddress(address)) { web.send(400,"text/plain","Use a label up to 32 bytes and a BLE address"); return; }
    strlcpy(favorites[slot].label,label.c_str(),33); strlcpy(favorites[slot].address,address.c_str(),18); favorites[slot].used=1; saveFavorite(slot);
    web.send(200,"text/plain","Favorite saved; rotating addresses may stop matching");
  });
  web.on("/api/journal",HTTP_GET,[]{ bool previous=web.arg("part")=="previous"; streamSaved(previous?"/journal-previous.jsonl":"/journal.jsonl","application/x-ndjson",previous?"pocket-journal-previous.jsonl":"pocket-journal.jsonl"); });
  web.on("/api/journal",HTTP_POST,[]{
    if(!authorized()) return;
    if(web.arg("op")=="clear") { if(storageReady) { LittleFS.remove("/journal.jsonl"); LittleFS.remove("/journal-previous.jsonl"); } web.send(200,"text/plain","Journal cleared"); return; }
    String label=web.arg("label"), time=web.arg("time"); label.trim();
    if(!label.length()||label.length()>80||time.length()>40) { web.send(400,"text/plain","Use a label up to 80 bytes"); return; }
    bool ok=snapshot(label,time); web.send(ok?200:503,"text/plain",ok?"Trip snapshot saved":"Snapshot storage failed");
  });
  web.on("/api/notes",HTTP_GET,[]{ streamSaved("/notes.txt","text/plain; charset=utf-8"); });
  web.on("/api/notes",HTTP_POST,[]{
    if(!authorized()) return;
    String text=web.arg("text"); if(text.length()>16384) { web.send(400,"text/plain","Notes limited to 16 KB"); return; }
    bool ok=storeNote(text); web.send(ok?200:503,"text/plain",ok?"Offline notes saved":"Notes storage failed");
  });
  web.on("/notes",HTTP_GET,[]{ web.send(200,"text/html",R"(<meta name="viewport" content="width=device-width"><title>Offline trip notes</title><style>body{font:18px system-ui;margin:24px;background:#081018;color:#dce9f0}pre{white-space:pre-wrap;overflow-wrap:anywhere}a{color:#70e8cf}</style><h1>Trip notes</h1><pre id="notes">Loading...</pre><a href="/">Dashboard</a><script>fetch('/api/notes').then(r=>r.text()).then(t=>document.getElementById('notes').textContent=t||'No notes saved yet. Add them on the dashboard.')</script>)"); });
  web.on("/api/remote",HTTP_POST,[]{
    if(!authorized()) return;
    if(web.arg("op")=="pair") { changeMode(REMOTE); web.send(remoteReady?200:503,"text/plain",remoteReady?"Select Pocket Travel Remote in your phone Bluetooth settings":"BLE initialization failed"); return; }
    uint32_t action; if(!number("action",5,action)) { web.send(400,"text/plain","Choose a valid remote action"); return; }
    bool ok=sendRemote(action); web.send(ok?200:409,"text/plain",ok?"Control sent":"Select remote mode and pair your phone first");
  });
  web.on("/api/country",HTTP_POST,[]{
    if(!authorized()) return;
    String country=web.arg("country");
    if(country!="US" && country!="GB") { web.send(400,"text/plain","Supported regions: US or GB"); return; }
    changeMode(HOME);
    if(esp_wifi_set_country_code(country.c_str(),true)!=ESP_OK) { web.send(503,"text/plain","Radio region update failed"); return; }
    countryCode=country; prefs.putString("country",countryCode); web.send(200,"text/plain","Radio region saved; use the region where you are located");
  });
}
