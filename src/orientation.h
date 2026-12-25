#pragma once
#include <Arduino.h>
#include <Wire.h>
#include "orientation_policy.h"

class MotionOrientation {
  uint8_t address=0;
  uint32_t lastPoll=0, sampleAt=0;
  bool read(uint8_t reg,uint8_t* bytes,size_t count) {
    Wire.beginTransmission(address); Wire.write(reg);
    if(Wire.endTransmission(false)!=0 || Wire.requestFrom(address,(uint8_t)count)!=count) return false;
    for(size_t i=0;i<count;i++) bytes[i]=Wire.read();
    return true;
  }
  bool write(uint8_t reg,uint8_t value) {
    Wire.beginTransmission(address); Wire.write(reg); Wire.write(value);
    return Wire.endTransmission()==0;
  }
public:
  FourWayOrientation pose;
  bool ready=false;
  float ax=0,ay=0,az=0,gx=0,gy=0,gz=0;
  bool healthy() const { return ready && sampleAt && uint32_t(millis()-sampleAt)<500; }
  void begin() {
    Wire.begin(12,11,400000); Wire.setTimeOut(10);
    uint8_t id=0;
    for(uint8_t a:{uint8_t(0x6A),uint8_t(0x6B)}) {
      address=a; if(read(0,&id,1) && id==0x05) break; address=0;
    }
    if(!address) { Serial.println("IMU not found; keeping current screen orientation"); return; }
    bool ok=write(0x60,0xFF); delay(100);
    ok=write(2,0x40)&&ok; // little-endian, auto-increment
    ok=write(8,0)&&ok;
    ok=write(3,0x34)&&ok; // accelerometer +/-16 g, 500 Hz setting
    ok=write(4,0x74)&&ok; // gyroscope +/-2048 degrees/s, same ODR
    ok=write(6,0x55)&&ok; // enable low-pass filters on both sensors
    ok=write(8,0x03)&&ok; // enable accelerometer and gyro
    const uint8_t regs[]={2,3,4,6,8}, values[]={0x40,0x34,0x74,0x55,0x03};
    for(int i=0;i<5;i++) { uint8_t value=0; ok=read(regs[i],&value,1) && value==values[i] && ok; }
    ready=ok;
    Serial.printf("IMU %s at 0x%02X; four-direction rotation\n",ready?"ready":"configuration failed",address);
  }
  bool poll(bool buttonDown) {
    uint32_t now=millis();
    if(!ready || uint32_t(now-lastPoll)<40) return false;
    if(uint32_t(now-lastPoll)>150) pose.cancelPending();
    lastPoll=now;
    uint8_t b[12];
    if(!read(0x35,b,sizeof(b))) { pose.cancelPending(); return false; }
    auto raw=[&](int i) { return (int16_t)(uint16_t(b[i]) | (uint16_t(b[i+1])<<8)); };
    ax=raw(0)/2048.f; ay=raw(2)/2048.f; az=raw(4)/2048.f;
    // A gyro that isn't reporting reads -32768 on every axis. Count that as still, or the picture would never turn.
    bool silent=raw(6)==-32768 && raw(8)==-32768 && raw(10)==-32768;
    gx=silent?0:raw(6)/16.f; gy=silent?0:raw(8)/16.f; gz=silent?0:raw(10)/16.f;
    sampleAt=now;
    return pose.update(ax,ay,az,gx,gy,gz,now,buttonDown);
  }
};
