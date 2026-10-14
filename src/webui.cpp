#include "webui.h"

#include <ArduinoJson.h>
#include <WiFi.h>

#include "config.h"
#include "crypto.h"
#include "netcfg.h"
#include "web_page.h"

namespace {

String randomDigits(size_t n) {
  String s;
  uint8_t buf[16];
  crypto::randomBytes(buf, sizeof(buf));
  for (size_t i = 0; i < n && i < sizeof(buf); ++i) s += char('0' + (buf[i] % 10));
  return s;
}

String randomAlnum(size_t n) {
  static const char* cs =
      "ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz23456789";
  String s;
  uint8_t buf[32];
  crypto::randomBytes(buf, sizeof(buf));
  size_t clen = strlen(cs);
  for (size_t i = 0; i < n && i < sizeof(buf); ++i) s += cs[buf[i] % clen];
  return s;
}

}  // namespace

bool WebUI::start() {
  if (_running) return true;
  if (!_vault || !_vault->isUnlocked()) return false;

  _pin = randomDigits(6);
  _token = randomAlnum(24);

  bool connected = false;
  if (netcfg::mode() == netcfg::MODE_STA && netcfg::staSsid().length() > 0) {
    // Join an existing WiFi network.
    _isAp = false;
    _ssid = netcfg::staSsid();
    WiFi.mode(WIFI_STA);
    WiFi.begin(_ssid.c_str(), netcfg::staPass().c_str());
    uint32_t t0 = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < 12000) delay(200);
    if (WiFi.status() == WL_CONNECTED) {
      _ip = WiFi.localIP().toString();
      connected = true;
    } else {
      WiFi.disconnect(true);  // give up, fall back to AP below
    }
  }

  if (!connected) {
    // Create our own OPEN access point (no WiFi password; PIN still required).
    _isAp = true;
    _ssid = String(AP_SSID_PREFIX) + randomAlnum(4);
    WiFi.mode(WIFI_AP);
    if (!WiFi.softAP(_ssid.c_str())) return false;
    _ip = WiFi.softAPIP().toString();
  }

  registerRoutes();
  // We need the Cookie header to read the session token.
  const char* headers[] = {"Cookie"};
  _server.collectHeaders(headers, 1);
  _server.begin();
  _running = true;
  return true;
}

void WebUI::stop() {
  if (!_running) return;
  _server.stop();
  if (_isAp)
    WiFi.softAPdisconnect(true);
  else
    WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  _token = "";
  _running = false;
}

bool WebUI::authed() {
  if (_token.isEmpty()) return false;
  String cookie = _server.header("Cookie");
  int idx = cookie.indexOf("pmauth=");
  if (idx < 0) return false;
  String val = cookie.substring(idx + 7);
  int end = val.indexOf(';');
  if (end >= 0) val = val.substring(0, end);
  val.trim();
  return val == _token;
}

void WebUI::sendUnauthorized() { _server.send(401, "text/plain", "unauthorized"); }

void WebUI::registerRoutes() {
  _server.on("/", HTTP_GET, [this]() {
    _server.send_P(200, "text/html", WEB_PAGE);
  });

  _server.on("/api/login", HTTP_POST, [this]() {
    JsonDocument doc;
    if (deserializeJson(doc, _server.arg("plain")) != DeserializationError::Ok) {
      _server.send(400, "text/plain", "bad json");
      return;
    }
    String pin = doc["pin"] | "";
    if (pin == _pin && !_pin.isEmpty()) {
      _server.sendHeader("Set-Cookie",
                         "pmauth=" + _token + "; Path=/; HttpOnly; SameSite=Strict");
      _server.send(200, "text/plain", "ok");
    } else {
      sendUnauthorized();
    }
  });

  _server.on("/api/logout", HTTP_POST, [this]() {
    _server.sendHeader("Set-Cookie", "pmauth=; Path=/; Max-Age=0");
    _server.send(200, "text/plain", "ok");
  });

  _server.on("/api/entries", HTTP_GET, [this]() {
    if (!authed()) return sendUnauthorized();
    JsonDocument doc;
    JsonArray arr = doc.to<JsonArray>();
    const auto& entries = _vault->entries();
    for (size_t i = 0; i < entries.size(); ++i) {
      JsonObject o = arr.add<JsonObject>();
      o["index"] = i;
      o["title"] = entries[i].title;
      o["username"] = entries[i].username;
      o["password"] = entries[i].password;
      o["url"] = entries[i].url;
      o["notes"] = entries[i].notes;
    }
    String out;
    serializeJson(doc, out);
    _server.send(200, "application/json", out);
  });

  // Create (index < 0) or update (index >= 0) an entry.
  _server.on("/api/save", HTTP_POST, [this]() {
    if (!authed()) return sendUnauthorized();
    JsonDocument doc;
    if (deserializeJson(doc, _server.arg("plain")) != DeserializationError::Ok) {
      _server.send(400, "text/plain", "bad json");
      return;
    }
    Entry e;
    e.title = doc["title"] | "";
    e.username = doc["username"] | "";
    e.password = doc["password"] | "";
    e.url = doc["url"] | "";
    e.notes = doc["notes"] | "";
    int index = doc["index"] | -1;
    bool ok = (index < 0) ? _vault->addEntry(e)
                          : _vault->updateEntry((size_t)index, e);
    _server.send(ok ? 200 : 500, "text/plain", ok ? "ok" : "error");
  });

  _server.on("/api/delete", HTTP_POST, [this]() {
    if (!authed()) return sendUnauthorized();
    JsonDocument doc;
    if (deserializeJson(doc, _server.arg("plain")) != DeserializationError::Ok) {
      _server.send(400, "text/plain", "bad json");
      return;
    }
    int index = doc["index"] | -1;
    bool ok = index >= 0 && _vault->removeEntry((size_t)index);
    _server.send(ok ? 200 : 500, "text/plain", ok ? "ok" : "error");
  });

  _server.on("/api/changemaster", HTTP_POST, [this]() {
    if (!authed()) return sendUnauthorized();
    JsonDocument doc;
    if (deserializeJson(doc, _server.arg("plain")) != DeserializationError::Ok) {
      _server.send(400, "text/plain", "bad json");
      return;
    }
    String master = doc["master"] | "";
    bool ok = master.length() > 0 && _vault->changeMaster(master);
    _server.send(ok ? 200 : 500, "text/plain", ok ? "ok" : "error");
  });

  // Current network config (never returns the stored WiFi password).
  _server.on("/api/netcfg", HTTP_GET, [this]() {
    if (!authed()) return sendUnauthorized();
    JsonDocument doc;
    doc["mode"] = (int)netcfg::mode();  // 0 = AP (open), 1 = STA
    doc["staSsid"] = netcfg::staSsid();
    doc["hasStaPass"] = netcfg::staPass().length() > 0;
    String out;
    serializeJson(doc, out);
    _server.send(200, "application/json", out);
  });

  // Update network config. Takes effect the next time the Web UI is started.
  _server.on("/api/netcfg", HTTP_POST, [this]() {
    if (!authed()) return sendUnauthorized();
    JsonDocument doc;
    if (deserializeJson(doc, _server.arg("plain")) != DeserializationError::Ok) {
      _server.send(400, "text/plain", "bad json");
      return;
    }
    int mode = doc["mode"] | 0;
    netcfg::setMode(mode == 1 ? netcfg::MODE_STA : netcfg::MODE_AP);
    // Only overwrite stored WiFi creds when an SSID is provided (so saving the
    // mode alone doesn't wipe them). A blank password field keeps the saved one.
    String ssid = doc["staSsid"] | "";
    if (ssid.length() > 0) {
      String pass = doc["staPass"] | "";
      if (pass.length() == 0) pass = netcfg::staPass();
      netcfg::setSta(ssid, pass);
    }
    _server.send(200, "text/plain", "ok");
  });

  _server.onNotFound([this]() { _server.send(404, "text/plain", "not found"); });
}
