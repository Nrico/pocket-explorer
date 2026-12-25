// Which screen is it? The S3 Mini Pro is sold with more than one kind, and nothing on the board says which. The kind this was
// made on is recognized by its ID and starts by itself. For any other, the wrong setting is black, scrambled, or shifted by a
// pixel or two with leftover memory showing along the edges, so the first start shows a test card for each setting in turn and
// saves the one you accept (NVS "screen": kind, shared by Forest Friends, Molecule Sim and the Neon games). Each card first
// paints red where its own setting doesn't reach, so a shifted one gets a red edge.
// Hold the right button while the board starts to choose again.
#pragma once
#include <Arduino.h>
#include <Preferences.h>
#include "font5x7.h"
#include "screen_id.h"

namespace screen {
struct Kind { int type, offX, offY; const char* name; };
static const Kind KINDS[] = { { 0, 2, 1, "Standard" }, { 1, 2, 1, "GC9107 A" }, { 1, 0, 0, "GC9107 B" }, { 1, 0, 32, "GC9107 C" } };   // offsets of the picture in the controller's memory
static const int COUNT = 4;
static int now = 0;                                          // index into KINDS
static int winX = 2, winY = 1;                               // where the picture goes in the controller's memory
static const uint8_t PIN_BTN[3] = { 0, 47, 48 }, PIN_RESET = 34, PIN_LIGHT = 33;

static bool isGC() { return KINDS[now].type == 1; }
static bool anyButton() { for (uint8_t p : PIN_BTN) if (digitalRead(p) == LOW) return true; return false; }
static void waitRelease() { while (anyButton()) delay(10); }

// cmd(command, data, length) sends one command to the screen
template <class Cmd> static void startGC9107(Cmd cmd) {
  static const uint8_t SEQ[] = {                             // command, length, data... (register values from LovyanGFX)
    0xFE, 0, 0xEF, 0, 0xB0, 1, 0xC0, 0xB2, 1, 0x2F, 0xB3, 1, 0x03, 0xB6, 1, 0x19, 0xB7, 1, 0x01, 0xAC, 1, 0xCB, 0xAB, 1, 0x0E, 0xB4, 1, 0x04,
    0xA8, 1, 0x19, 0xB8, 1, 0x08, 0xE8, 1, 0x24, 0xE9, 1, 0x48, 0xEA, 1, 0x22, 0xC6, 1, 0x30, 0xC7, 1, 0x18,
    0xF0, 14, 0x01, 0x2b, 0x23, 0x3c, 0xb7, 0x12, 0x17, 0x60, 0x00, 0x06, 0x0c, 0x17, 0x12, 0x1f,
    0xF1, 14, 0x05, 0x2e, 0x2d, 0x44, 0xd6, 0x15, 0x17, 0xa0, 0x02, 0x0d, 0x0d, 0x1a, 0x18, 0x1f,
    0x3A, 1, 0x55, 0x36, 1, 0x08, 0x21, 0 };                 // 16-bit color, BGR and no mirroring, inverted
  digitalWrite(PIN_RESET, HIGH); delay(10); digitalWrite(PIN_RESET, LOW); delay(20); digitalWrite(PIN_RESET, HIGH); delay(120);
  for (size_t i = 0; i < sizeof SEQ; i += 2 + SEQ[i + 1]) { cmd(SEQ[i], SEQ + i + 2, SEQ[i + 1]); if (i < 4) delay(5); }
  cmd(0x11, nullptr, 0); delay(120);                         // wake
  cmd(0x29, nullptr, 0); delay(20);                          // display on
}

static void text(uint16_t* fb, int y, const char* s, int scale, uint16_t c) {
  int x = 64 - int(strlen(s)) * 3 * scale + scale / 2;
  for (; *s; s++, x += 6 * scale)
    for (int i = 0; i < 5; i++) for (int j = 0; j < 7; j++) if (FONT5X7[uint8_t(*s) * 5 + i] >> j & 1)
      for (int k = 0; k < scale * scale; k++) { int px = x + i * scale + k % scale, py = y + j * scale + k / scale; if (px >= 0 && px < 128 && py >= 0 && py < 128) fb[py * 128 + px] = c; }
}
static void card(uint16_t* fb, int i) {
  for (int k = 0; k < 128 * 128; k++) fb[k] = 0xEF7D;
  char n[24]; snprintf(n, sizeof n, "Screen %d of %d", i + 1, COUNT);
  text(fb, 14, n, 1, 0x2145); text(fb, 30, "No red", 2, 0x2145); text(fb, 48, "edge?", 2, 0x2145);
  text(fb, 74, "Press any", 2, 0x2145); text(fb, 92, "button", 2, 0x2145); text(fb, 112, KINDS[i].name, 1, 0x2145);
  text(fb, 79, "Press any", 2, 0x2145); text(fb, 97, "button", 2, 0x2145); text(fb, 115, KINDS[i].name, 1, 0x2145);
}

// known: readId() gave KNOWN_ID.
// startPlain() starts the screen with plain commands; show() sends fb to winX, winY and waits until it is there.
template <class StartPlain, class Cmd, class Show> static void begin(bool known, uint16_t* fb, StartPlain startPlain, Cmd cmd, Show show) {
  for (uint8_t b : PIN_BTN) pinMode(b, INPUT_PULLUP);
  auto place = [&](int x, int y) { winX = x; winY = y; };
  // Start screen i with the light off, and fill the memory that only the other setting would show.
  auto open = [&](int i, uint16_t around) {
    now = i; digitalWrite(PIN_LIGHT, LOW); if (isGC()) startGC9107(cmd); else startPlain(); digitalWrite(PIN_LIGHT, LOW);
    for (int k = 0; k < 128 * 128; k++) fb[k] = around;
    if (i == 2) place(2, 1); else place(0, 0);
    show(); place(KINDS[i].offX, KINDS[i].offY);
  };
  auto lit = [&] { show(); delay(12); digitalWrite(PIN_LIGHT, HIGH); };
  Preferences p; p.begin("screen", false);
  int saved = known ? 0 : p.getInt("kind", -1);
  if (saved >= 0 && saved < COUNT && (known || digitalRead(PIN_BTN[2]) == HIGH)) {
    open(saved, 0); lit(); p.end();                              // fb is still black here
    Serial.printf("screen: %s\n", KINDS[now].name);
    return;
  }
  for (int i = 0, last = 0, picked = -1; picked < 0; last = i, i = (i + 1) % COUNT) {
    open(i, 0xF800); card(fb, i); lit();
    Serial.printf("screen card %d: %s\n", i + 1, KINDS[i].name);
    if (i == 0 && last == 0) waitRelease();
    for (uint32_t t0 = millis(); millis() - t0 < 5000 && picked < 0; delay(10))
      if (anyButton()) picked = millis() - t0 < 350 ? last : i;   // a press just after the change was meant for the card before
    if (picked >= 0) {
      open(picked, 0);
      p.putInt("kind", picked);
      lit();
      Serial.printf("screen saved: %s\n", KINDS[picked].name);
    }
  }
  p.end(); waitRelease();
}
}
