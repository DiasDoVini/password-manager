# Cardputer Password Vault

An encrypted password manager firmware for the [M5Stack Cardputer](https://docs.m5stack.com/en/core/Cardputer)
(ESP32-S3 / M5StampS3), with three core features:

- **Encrypted vault** — credentials are stored on the internal flash (LittleFS)
  encrypted with **AES-256-GCM**. The key is derived from a master password via
  **PBKDF2-HMAC-SHA256**. Nothing is stored in plaintext; a wrong master password
  simply fails GCM tag verification.
- **Auto-type** — the Cardputer acts as a **USB HID keyboard** and types a
  selected password (or username + Tab + password) into the connected host.
- **Web management UI** — a toggleable WiFi Access Point serves a simple page to
  add / edit / delete credentials from a phone or laptop. It is **off by default**
  and gated by a random WiFi password + a random PIN, both shown on the device.

## Project layout

```
platformio.ini        PlatformIO config (board = m5stack-stamps3, USB HID mode)
src/
  main.cpp            setup/loop wiring
  config.h            tunables (iterations, paths, key delay)
  crypto.{h,cpp}      mbedTLS wrappers: PBKDF2, AES-256-GCM, RNG
  vault.{h,cpp}       vault model + encrypted load/save + lock/unlock
  autotype.{h,cpp}    USB HID keyboard (auto-type)
  webui.{h,cpp}       WiFi AP + web server (management API)
  web_page.h          embedded single-page web UI
  ui.{h,cpp}          on-device LCD/keyboard UI state machine
```

## Building & flashing

The toolchain is installed in a local Python virtualenv (`.venv`).

```bash
source .venv/bin/activate      # gets `pio` on PATH
pio run                        # compile
pio run -t upload              # flash (Cardputer connected via USB-C)
pio device monitor            # serial logs (115200)
```

> **Flashing note (important):** this firmware uses the TinyUSB stack
> (`ARDUINO_USB_MODE=0`) so it can present as a USB keyboard. That disables the
> automatic download-mode reset on some hosts. If `pio run -t upload` can't
> connect, put the board in download mode manually: **hold the G0 button while
> plugging in USB / pressing reset**, then run the upload. After flashing, press
> reset to run the firmware.

## First run

1. On boot you'll be asked to **set a master password**. Type it and press
   **Enter** — this creates a new empty encrypted vault.
2. On later boots the same screen asks for the master password to **unlock**.

## On-device controls

| Screen  | Keys |
|---------|------|
| Unlock  | type password, **Enter** to unlock |
| List    | `;` up · `.` down · **Enter** open · `a` add entry · `w` toggle Web UI · `m` switch network mode (AP/STA) · `l` lock |
| Detail  | **Enter** auto-type password · `u` auto-type user+Tab+pass · `s` show/hide · `e` edit · `d` delete · `` ` `` back |
| Edit    | **Tab** next field · type to edit · **Enter** save · `` ` `` cancel |
| Web     | `w` stop Web UI · `` ` `` back to list |

### Adding / editing entries on the device

From the list, press `a` to add (or `e` on an open entry to edit). Move between
the Title / User / Pass / URL / Notes fields with **Tab**, type to fill the
active field, and press **Enter** to save (`` ` `` cancels). Delete from an
entry's detail screen with `d`, then `y` to confirm.

### Auto-type

With the Cardputer plugged into a computer via USB-C, open the entry you want,
place the cursor in the target field on the host, and press **Enter** to type the
password (or `u` for username + Tab + password).

> **Keyboard layout:** HID sends US-QWERTY scancodes. If your host uses a
> different layout, symbols may be mistyped. Prefer passwords with characters
> that map the same across layouts, or set the host to US while auto-typing.

## Web management UI

1. From the list screen press `w`. The device starts a WiFi AP and shows:
   **WiFi name**, **WiFi password**, **URL** (e.g. `http://192.168.4.1`) and a
   **6-digit PIN**.
2. Connect your phone/laptop to that WiFi, open the URL, and enter the PIN.
3. Add / edit / delete credentials, or change the master password. Every change
   is immediately re-encrypted and saved to flash.
4. Press `w` again on the device to shut the AP down.

Security model: the Web UI only runs while the vault is unlocked, requires
being physically near the device (WiFi password + PIN are on the screen), and
tears down WiFi completely when stopped.

## Crypto details

- KDF: PBKDF2-HMAC-SHA256, 50 000 iterations (`PBKDF2_ITERS` in `config.h`),
  16-byte random salt.
- Cipher: AES-256-GCM, 12-byte random IV per save, 16-byte auth tag.
- The header (magic, version, salt, iterations, IV) is bound as GCM additional
  authenticated data, so it can't be altered without failing verification.
- Saves are written to a temp file then renamed, to avoid corrupting the vault
  on a mid-write crash.

## Limitations / ideas

- No cloud sync (by design). Back up by copying the `/vault.dat` file.
- Auto-type assumes US keyboard layout on the host.
- A lost master password is unrecoverable (that's the point).
