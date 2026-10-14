#pragma once
#include <Arduino.h>

// Persistent network configuration for the web management UI, stored in NVS.
// Lets the device either create its own open Access Point, or join an existing
// WiFi network (station mode).
namespace netcfg {

enum Mode : uint8_t { MODE_AP = 0, MODE_STA = 1 };

Mode mode();
void setMode(Mode m);

// Credentials of the existing WiFi to join in STA mode.
String staSsid();
String staPass();
void setSta(const String& ssid, const String& pass);

}  // namespace netcfg
