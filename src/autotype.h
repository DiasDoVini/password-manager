#pragma once
#include <Arduino.h>

// Simulates a USB keyboard so a selected credential can be "typed" into the
// host the Cardputer is plugged into.
//
// NOTE: the HID layer sends US-QWERTY scancodes. If the host is set to a
// different keyboard layout, symbols in passwords may be mistyped. See README.
namespace autotype {

// Initialise the USB HID keyboard. Call once from setup().
void begin();

// Type an arbitrary string, char by char.
void typeString(const String& s);

// Type username, press Tab, then type password (common login-form pattern).
void typeUserPass(const String& user, const String& pass);

}  // namespace autotype
