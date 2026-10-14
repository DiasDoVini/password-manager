#include "autotype.h"

#include <USB.h>
#include <USBHIDKeyboard.h>

#include "config.h"

static USBHIDKeyboard kb;

void autotype::begin() {
  USB.begin();
  kb.begin();
}

void autotype::typeString(const String& s) {
  for (size_t i = 0; i < s.length(); ++i) {
    // write() maps '\t' -> Tab and '\n' -> Enter; other printable ASCII is sent
    // using the US-QWERTY scancode table built into USBHIDKeyboard.
    kb.write((uint8_t)s[i]);
    delay(AUTOTYPE_KEY_DELAY_MS);
  }
}

void autotype::typeUserPass(const String& user, const String& pass) {
  typeString(user);
  kb.write('\t');
  delay(AUTOTYPE_KEY_DELAY_MS);
  typeString(pass);
}
