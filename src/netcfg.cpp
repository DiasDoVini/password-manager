#include "netcfg.h"

#include <Preferences.h>

namespace {
const char* NS = "netcfg";
Preferences prefs;
}  // namespace

netcfg::Mode netcfg::mode() {
  prefs.begin(NS, /*readOnly=*/true);
  Mode m = static_cast<Mode>(prefs.getUChar("mode", MODE_AP));
  prefs.end();
  return m;
}

void netcfg::setMode(Mode m) {
  prefs.begin(NS, false);
  prefs.putUChar("mode", static_cast<uint8_t>(m));
  prefs.end();
}

String netcfg::staSsid() {
  prefs.begin(NS, true);
  String s = prefs.getString("ssid", "");
  prefs.end();
  return s;
}

String netcfg::staPass() {
  prefs.begin(NS, true);
  String s = prefs.getString("pass", "");
  prefs.end();
  return s;
}

void netcfg::setSta(const String& ssid, const String& pass) {
  prefs.begin(NS, false);
  prefs.putString("ssid", ssid);
  prefs.putString("pass", pass);
  prefs.end();
}
