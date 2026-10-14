#include <M5Cardputer.h>

#include "autotype.h"
#include "ui.h"
#include "vault.h"
#include "webui.h"

Vault vault;
WebUI web;
Ui ui;

void setup() {
  auto cfg = M5.config();
  M5Cardputer.begin(cfg, true);  // true => enable the built-in keyboard
  M5Cardputer.Display.setRotation(1);
  M5Cardputer.Display.setBrightness(120);

  autotype::begin();  // bring up the USB HID keyboard
  vault.begin();      // mount LittleFS
  web.begin(&vault);
  ui.begin(&vault, &web);
}

void loop() {
  M5Cardputer.update();
  ui.update();
  web.loop();  // no-op unless the web server is running
  delay(5);
}
