#pragma once
void setupPacketRoutes(){
  web.on("/api/radio",HTTP_GET,[]{web.send(200,"application/json",packetsJson());});
  web.on("/api/listen",HTTP_POST,[]{
    if(!authorized())return;
    if(web.arg("op")=="clear"){portENTER_CRITICAL(&packetLock);packets.focus(false,nullptr);portEXIT_CRITICAL(&packetLock);wifiFocus="";wifiFocusChannel=0;web.send(200,"text/plain","Full-world sampling restored");return;}
    String kind=web.arg("kind"),address=web.arg("address");uint8_t mac[6];
    if((kind!="wifi"&&kind!="ble")||!parsePacketMac(address,mac)){web.send(400,"text/plain","Choose an observed Wi-Fi or BLE address");return;}
    bool found=false;int channel=0;if(kind=="wifi"){for(int i=0;i<wifiCount;i++)if(address.equalsIgnoreCase(wifiRows[i].addr)){found=true;channel=wifiRows[i].channel;}}
    else{portENTER_CRITICAL(&bleLock);for(int i=0;i<bleCount;i++)if(address.equalsIgnoreCase(bleRows[i].addr))found=true;portEXIT_CRITICAL(&bleLock);}
    if(!found){web.send(409,"text/plain","Signal is no longer in the device's observation cache");return;}
    if(mode!=WORLD)changeMode(WORLD);
    portENTER_CRITICAL(&packetLock);packets.focus(kind=="ble",mac);portEXIT_CRITICAL(&packetLock);
    if(kind=="wifi"){wifiFocus=address;wifiFocus.toUpperCase();wifiFocusChannel=channel;}
    else{wifiFocus="";wifiFocusChannel=0;}
    web.send(200,"text/plain","Listening selected; samples alternate between radios. No BLE connection is made.");
  });
  web.on("/api/ping",HTTP_POST,[]{
    if(!authorized())return;IPAddress target;String input=web.arg("ip");if(!target.fromString(input)){web.send(400,"text/plain","Choose a listed ping target");return;}
    bool allowed=target==IPAddress(127,0,0,1)||target==localAddress||(mode==ROUTER&&WiFi.status()==WL_CONNECTED&&target==WiFi.gatewayIP());
    wifi_sta_mac_ip_list_t clients;pingClients(clients);for(int i=0;i<clients.num;i++)if(target==IPAddress(clients.sta[i].ip.addr)&&target!=IPAddress())allowed=true;
    if(!allowed){web.send(400,"text/plain","Ping targets are limited to Pocket, its connected gateway, and associated hotspot clients");return;}
    if(!startWorldPing(target)){web.send(429,"text/plain","A ping is running or cooling down; wait ten seconds between tests");return;}
    web.send(202,"text/plain","Three ICMP requests scheduled");
  });
}
