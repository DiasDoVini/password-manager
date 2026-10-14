#pragma once
#include <Arduino.h>
#include <WebServer.h>

#include "vault.h"

// Toggleable web server for managing the vault from a phone/laptop. Only usable
// while the vault is unlocked on the device. Runs in one of two network modes
// (see netcfg):
//   - AP:  the device creates its own OPEN WiFi network (no WiFi password)
//   - STA: the device joins an existing WiFi network
//
// In both modes access is gated by a numeric PIN (random, shown on the device
// screen) exchanged for a session cookie.
class WebUI {
 public:
  void begin(Vault* v) { _vault = v; }

  // Bring up the AP + server. Generates a fresh SSID/password/PIN each time.
  bool start();
  // Tear everything down.
  void stop();
  bool isRunning() const { return _running; }

  // Must be pumped from loop() while running.
  void loop() { if (_running) _server.handleClient(); }

  const String& ssid() const { return _ssid; }
  const String& pin() const { return _pin; }
  const String& ip() const { return _ip; }
  bool isAp() const { return _isAp; }  // true = own open AP, false = joined STA

 private:
  WebServer _server{80};
  Vault* _vault = nullptr;
  bool _running = false;
  bool _isAp = true;
  String _ssid, _pin, _ip, _token;

  void registerRoutes();
  bool authed();
  void sendUnauthorized();
};
