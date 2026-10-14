#pragma once

// On-flash location of the encrypted vault (LittleFS).
#define VAULT_PATH "/vault.dat"

// File format identifiers.
#define VAULT_MAGIC "PMV1"   // 4 bytes
#define VAULT_VERSION 1

// PBKDF2-HMAC-SHA256 iteration count used to stretch the master password into
// the AES key. Higher = slower brute force but slower unlock on the device.
// ~50k is a reasonable balance on the ESP32-S3 (which has SHA HW acceleration).
#define PBKDF2_ITERS 50000u

// WiFi AP name prefix for the management web UI (a random suffix is appended).
#define AP_SSID_PREFIX "Vault-"

// Delay between simulated keystrokes during auto-type (ms). Small delays make
// typing reliable across hosts that debounce fast HID input.
#define AUTOTYPE_KEY_DELAY_MS 12
