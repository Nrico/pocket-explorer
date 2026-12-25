#pragma once
#include <Arduino.h>
#include <SPI.h>
#include <esp_heap_caps.h>
#include "font.h"
#include "screen_choice.h"
#include "orientation_policy.h"

// S3 Mini Pro screen. Which kind it is gets worked out in screen_choice.h.
// The 32 KB framebuffer is sent in byte-swapped 16-row bursts from an
// internal buffer, far faster than one 16-bit SPI transaction per pixel.
class Screen {
  SPIClass spi{FSPI};
  uint16_t* pixels=nullptr;
  uint16_t* burst=nullptr;
  static constexpr int BURST_ROWS=16;
  uint8_t rotation=0;
  void cmd(uint8_t c, const uint8_t* p=nullptr, size_t n=0) {
    digitalWrite(35,LOW); digitalWrite(36,LOW); spi.transfer(c);
    digitalWrite(36,HIGH); if(n) spi.writeBytes(p,n); digitalWrite(35,HIGH);
  }
  static inline uint16_t swap(uint16_t c) { return (c>>8)|(c<<8); }
public:
  uint32_t lastShowUs=0;
  void setRotation(uint8_t value) { rotation=value&3; }
  void begin() {
    bool known=screen::readId()==screen::KNOWN_ID;
    // PSRAM keeps ~32 KB of internal heap free for Wi-Fi, BLE and the web
    // server; the burst buffer below is internal and DMA-capable.
    pixels=(uint16_t*)heap_caps_calloc(128*128,sizeof(uint16_t),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if(!pixels) pixels=(uint16_t*)heap_caps_calloc(128*128,sizeof(uint16_t),MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
    burst=(uint16_t*)heap_caps_malloc(128*BURST_ROWS*sizeof(uint16_t),MALLOC_CAP_DMA|MALLOC_CAP_INTERNAL);
    if(!pixels||!burst) { Serial.println("Screen buffer allocation failed"); return; }
    for(int p:{33,34,35,36}) pinMode(p,OUTPUT);
    digitalWrite(33,LOW); digitalWrite(35,HIGH);
    spi.begin(40,-1,38,35); spi.beginTransaction(SPISettings(40000000,MSBFIRST,SPI_MODE0));
    screen::begin(known,pixels,[&]{ startPlain(); },[&](uint8_t c,const uint8_t* d,size_t n){ cmd(c,d,n); },[&]{ show(0); });
  }
  void startPlain() {
    digitalWrite(34,HIGH); delay(10); digitalWrite(34,LOW); delay(20); digitalWrite(34,HIGH); delay(120);
    cmd(0x01); delay(120);
    uint8_t v=0x55; cmd(0x3A,&v,1); v=0x08; cmd(0x36,&v,1); // BGR, not mirrored: show() turns the picture
    cmd(0x21); cmd(0x11); delay(120); cmd(0x13); cmd(0x29); delay(20);
  }
  uint16_t* buffer() { return pixels; }
  void clear(uint16_t c=0x0841) { if(pixels) { uint32_t two=(uint32_t)c<<16|c; auto* p=(uint32_t*)pixels; for(int i=0;i<128*64;i++) p[i]=two; } }
  inline void pixel(int x,int y,uint16_t c) { if(pixels && (unsigned)x<128 && (unsigned)y<128) pixels[y*128+x]=c; }
  inline uint16_t get(int x,int y) const { return (pixels && (unsigned)x<128 && (unsigned)y<128) ? pixels[y*128+x] : 0; }
  void rect(int x,int y,int w,int h,uint16_t c) {
    if(!pixels) return;
    int x0=max(0,x),x1=min(128,x+w),y0=max(0,y),y1=min(128,y+h);
    for(int j=y0;j<y1;j++) { uint16_t* row=pixels+j*128; for(int i=x0;i<x1;i++) row[i]=c; }
  }
  void frame(int x,int y,int w,int h,uint16_t c) { rect(x,y,w,1,c); rect(x,y+h-1,w,1,c); rect(x,y,1,h,c); rect(x+w-1,y,1,h,c); }
  // Darken (shift>0) a region for translucent panels and shadows.
  void shade(int x,int y,int w,int h,int shift=1) {
    if(!pixels) return;
    int x0=max(0,x),x1=min(128,x+w),y0=max(0,y),y1=min(128,y+h);
    uint16_t mask=shift==1?0x7BEF:shift==2?0x39E7:0x18E3;
    for(int j=y0;j<y1;j++) { uint16_t* row=pixels+j*128; for(int i=x0;i<x1;i++) row[i]=(row[i]>>shift)&mask; }
  }
  // 50/50 blend of a colour into a region.
  void tint(int x,int y,int w,int h,uint16_t c) {
    if(!pixels) return;
    int x0=max(0,x),x1=min(128,x+w),y0=max(0,y),y1=min(128,y+h); uint16_t half=(c>>1)&0x7BEF;
    for(int j=y0;j<y1;j++) { uint16_t* row=pixels+j*128; for(int i=x0;i<x1;i++) row[i]=((row[i]>>1)&0x7BEF)+half; }
  }
  void oval(int x,int y,int rx,int ry,uint16_t c) {
    if(rx<1||ry<1) { if(rx>=0&&ry>=0) rect(x-rx,y-ry,rx*2+1,ry*2+1,c); return; }
    if(y+ry<0||y-ry>127||x+rx<0||x-rx>127) return;
    for(int dy=-ry;dy<=ry;dy++){int dx=(int)(rx*sqrtf(max(0.f,1.f-float(dy*dy)/float(ry*ry)))+.35f);rect(x-dx,y+dy,dx*2+1,1,c);}
  }
  void circle(int x,int y,int r,uint16_t c) {
    if(r<1) { pixel(x,y,c); return; }
    int dx=r,dy=0,err=1-r;
    while(dx>=dy) {
      pixel(x+dx,y+dy,c);pixel(x-dx,y+dy,c);pixel(x+dx,y-dy,c);pixel(x-dx,y-dy,c);
      pixel(x+dy,y+dx,c);pixel(x-dy,y+dx,c);pixel(x+dy,y-dx,c);pixel(x-dy,y-dx,c);
      dy++; if(err<0) err+=2*dy+1; else { dx--; err+=2*(dy-dx)+1; }
    }
  }
  void line(int x0,int y0,int x1,int y1,uint16_t c) {
    int dx=abs(x1-x0),sx=x0<x1?1:-1,dy=-abs(y1-y0),sy=y0<y1?1:-1,err=dx+dy;
    for(int guard=0;guard<400;guard++) { pixel(x0,y0,c); if(x0==x1&&y0==y1) break; int e2=2*err; if(e2>=dy){err+=dy;x0+=sx;} if(e2<=dx){err+=dx;y0+=sy;} }
  }
  void triangle(int x0,int y0,int x1,int y1,int x2,int y2,uint16_t c) {
    if(y0>y1){std::swap(y0,y1);std::swap(x0,x1);} if(y1>y2){std::swap(y1,y2);std::swap(x1,x2);} if(y0>y1){std::swap(y0,y1);std::swap(x0,x1);}
    if(y2==y0) { rect(min(x0,min(x1,x2)),y0,max(x0,max(x1,x2))-min(x0,min(x1,x2))+1,1,c); return; }
    for(int y=max(0,y0);y<=min(127,y2);y++) {
      int a=x0+(x2-x0)*(y-y0)/(y2-y0), b=y<y1?(y1==y0?x1:x0+(x1-x0)*(y-y0)/(y1-y0)):(y2==y1?x1:x1+(x2-x1)*(y-y1)/(y2-y1));
      if(a>b) std::swap(a,b); rect(a,y,b-a+1,1,c);
    }
  }
  int textWidth(const String& s,int scale=1) const { return s.length()*6*scale; }
  void text(int x,int y,const String& s,uint16_t c=0xFFFF,int scale=1) {
    for(unsigned char ch:s) {
      if(x+5*scale>128) break;
      if(ch<32 || ch>126) ch='?';
      if(x>-6*scale) for(int i=0;i<5;i++) { uint8_t bits=font[ch*5+i]; if(!bits) continue; for(int j=0;j<8;j++) if(bits&(1<<j)) { if(scale==1) pixel(x+i,y+j,c); else rect(x+i*scale,y+j*scale,scale,scale,c); } }
      x+=6*scale;
    }
  }
  // Text with a 1 px dark outline so it stays readable over busy scenes.
  void label(int x,int y,const String& s,uint16_t c=0xFFFF,uint16_t outline=0x0000) {
    text(x-1,y,s,outline); text(x+1,y,s,outline); text(x,y-1,s,outline); text(x,y+1,s,outline); text(x,y,s,c);
  }
  void centered(int y,const String& s,uint16_t c=0xFFFF,int scale=1) { text(64-textWidth(s,scale)/2,y,s,c,scale); }
  // Cyberpunk post-effects: CRT scanlines and an occasional glitch slice.
  void scanlines() {
    if(!pixels) return;
    for(int y=1;y<128;y+=2) { uint16_t* row=pixels+y*128; for(int x=0;x<128;x++) row[x]-=(row[x]>>2)&0x39E7; }
  }
  void glitch(uint32_t now) {
    if(!pixels) return;
    uint32_t phase=now%4300; if(phase>140) return;
    uint32_t h=(now/140)*2654435761u;
    for(int band=0;band<3;band++) {
      int y=(h>>(band*7))%120, rows=2+((h>>(band*5+3))&3), shift=int((h>>(band*3+11))%9)-4; if(!shift) shift=3;
      for(int r=y;r<min(128,y+rows);r++) {
        uint16_t tmp[128]; uint16_t* row=pixels+r*128; memcpy(tmp,row,256);
        for(int x=0;x<128;x++) { int src=x-shift; uint16_t c=(src>=0&&src<128)?tmp[src]:0; row[x]=band==1?(c|0xF800):band==2?(c|0x001F):c; }
      }
    }
  }
  // Corner brackets: the HUD frame motif.
  void brackets(int x,int y,int w,int h,uint16_t c,int len=5) {
    rect(x,y,len,1,c); rect(x,y,1,len,c); rect(x+w-len,y,len,1,c); rect(x+w-1,y,1,len,c);
    rect(x,y+h-1,len,1,c); rect(x,y+h-len,1,len,c); rect(x+w-len,y+h-1,len,1,c); rect(x+w-1,y+h-len,1,len,c);
  }
  void dump() {
    if(!pixels)return;Serial.println("FRAME BEGIN");
    char row[513];for(int y=0;y<128;y++){for(int x=0;x<128;x++)snprintf(row+x*4,5,"%04x",pixels[y*128+x]);Serial.println(row);}Serial.println("FRAME END");
  }
  void show() { show(rotation+2); } // the motion sensor sits upside down to the screen
  void show(uint8_t turn) {
    if(!pixels||!burst) return;
    uint32_t started=micros();
    uint8_t x[]={0,(uint8_t)screen::winX,0,(uint8_t)(screen::winX+127)}, y[]={0,(uint8_t)screen::winY,0,(uint8_t)(screen::winY+127)};
    cmd(0x2A,x,4); cmd(0x2B,y,4); cmd(0x2C);
    digitalWrite(35,LOW); digitalWrite(36,HIGH);
    // Rotate the pixels rather than the controller's GRAM window so offsets
    // stay identical for both display variants.
    for(int band=0;band<128;band+=BURST_ROWS) {
      uint16_t* out=burst; int start=band*128, end=start+128*BURST_ROWS;
      switch(turn&3) {
        case 0: for(int i=start;i<end;i++) *out++=swap(pixels[i]); break;
        case 2: for(int i=start;i<end;i++) *out++=swap(pixels[128*128-1-i]); break;
        default: for(int i=start;i<end;i++) *out++=swap(pixels[displayPixelIndex(i,turn)]); break;
      }
      spi.writeBytes((const uint8_t*)burst,128*BURST_ROWS*2);
    }
    digitalWrite(35,HIGH);
    lastShowUs=micros()-started;
  }
};
