#include "ui.h"

#include "autotype.h"
#include "netcfg.h"

namespace {
constexpr int SCREEN_W = 240;
constexpr int SCREEN_H = 135;

String fit(const String& s, size_t n) {
  if (s.length() <= n) return s;
  return s.substring(0, n - 1) + "~";
}

// Show the tail of a string that's too long, so the caret area stays visible
// while typing into a field.
String fitTail(const String& s, size_t n) {
  if (s.length() <= n) return s;
  return "~" + s.substring(s.length() - (n - 1));
}
}  // namespace

void Ui::begin(Vault* vault, WebUI* web) {
  _vault = vault;
  _web = web;
  _firstRun = !_vault->exists();
  _screen = UNLOCK;
  _dirty = true;
}

void Ui::update() {
  // Dismiss transient messages once they expire.
  if (_screen == MESSAGE && millis() >= _msgUntil) {
    _screen = _returnScreen;
    _dirty = true;
  }

  if (M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed()) {
    if (_screen == EDIT)
      handleEditKey(M5Cardputer.Keyboard.keysState());
    else
      handleKey(M5Cardputer.Keyboard.keysState());
  }

  if (_dirty) {
    render();
    _dirty = false;
  }
}

void Ui::handleKey(const Keyboard_Class::KeysState& ks) {
  // A single key event may report a backtick as the "escape/back" key.
  bool back = false;
  for (char c : ks.word)
    if (c == '`') back = true;

  switch (_screen) {
    case UNLOCK: {
      if (ks.enter) {
        doUnlock();
      } else if (ks.del) {
        if (_input.length()) _input.remove(_input.length() - 1);
        _dirty = true;
      } else if (ks.space) {
        _input += ' ';
        _dirty = true;
      } else {
        for (char c : ks.word) {
          if (c >= 32 && c < 127) _input += c;
        }
        _dirty = true;
      }
      break;
    }

    case LIST: {
      size_t n = _vault->count();
      bool up = false, down = false;
      char action = 0;
      for (char c : ks.word) {
        if (c == ';') up = true;
        else if (c == '.') down = true;
        else if (c == 'w' || c == 'l' || c == 'a' || c == 'm') action = c;
      }
      if (up && _sel > 0) {
        _sel--;
        _dirty = true;
      } else if (down && _sel + 1 < (int)n) {
        _sel++;
        _dirty = true;
      } else if (action == 'a') {
        startEdit(/*isNew=*/true);
      } else if (action == 'm') {
        toggleNetMode();
      } else if (ks.enter) {
        if (n == 0) {
          showMessage("No entries.\nPress 'a' to add.", 1500, LIST);
        } else {
          _showPass = false;
          _deleteArmed = false;
          _screen = DETAIL;
          _dirty = true;
        }
      } else if (action == 'w') {
        toggleWeb();
      } else if (action == 'l') {
        if (_web->isRunning()) _web->stop();
        _vault->lock();
        _input = "";
        _sel = 0;
        _scroll = 0;
        _firstRun = false;
        _screen = UNLOCK;
        _dirty = true;
      }
      break;
    }

    case DETAIL: {
      if (back) {
        _deleteArmed = false;
        _screen = LIST;
        _dirty = true;
      } else if (ks.enter) {
        if (_deleteArmed) {
          _deleteArmed = false;
          _dirty = true;
        } else {
          autoType(false);
        }
      } else {
        for (char c : ks.word) {
          if (_deleteArmed) {
            // Awaiting confirmation: only 'y' deletes; anything else cancels.
            if (c == 'y') {
              int idx = _sel;
              if (_vault->removeEntry(idx)) {
                if (_sel >= (int)_vault->count()) _sel = _vault->count() - 1;
                if (_sel < 0) _sel = 0;
                _deleteArmed = false;
                showMessage("Deleted", 700, LIST);
              } else {
                _deleteArmed = false;
                showMessage("Delete failed", 1000, DETAIL);
              }
            } else {
              _deleteArmed = false;
              _dirty = true;
            }
            break;
          }
          if (c == 'u') autoType(true);
          else if (c == 's') {
            _showPass = !_showPass;
            _dirty = true;
          } else if (c == 'e') {
            startEdit(/*isNew=*/false);
          } else if (c == 'd') {
            _deleteArmed = true;
            _dirty = true;
          }
        }
      }
      break;
    }

    case WEB: {
      if (back) {
        _screen = LIST;
        _dirty = true;
      } else {
        for (char c : ks.word)
          if (c == 'w') toggleWeb();
      }
      break;
    }

    case MESSAGE:
      break;
  }
}

void Ui::handleEditKey(const Keyboard_Class::KeysState& ks) {
  // Field order matches _editField: 0..4.
  String* fields[] = {&_edit.title, &_edit.username, &_edit.password,
                      &_edit.url, &_edit.notes};

  bool cancel = false;
  for (char c : ks.word)
    if (c == '`') cancel = true;

  if (cancel) {
    _screen = _editIsNew ? LIST : DETAIL;
    _dirty = true;
  } else if (ks.enter) {
    saveEdit();
  } else if (ks.tab) {
    _editField = (_editField + 1) % 5;  // cycle through fields
    _dirty = true;
  } else if (ks.del) {
    String* f = fields[_editField];
    if (f->length()) f->remove(f->length() - 1);
    _dirty = true;
  } else if (ks.space) {
    *fields[_editField] += ' ';
    _dirty = true;
  } else {
    for (char c : ks.word) {
      if (c >= 32 && c < 127 && c != '`') *fields[_editField] += c;
    }
    _dirty = true;
  }
}

void Ui::startEdit(bool isNew) {
  _editIsNew = isNew;
  _edit = isNew ? Entry() : _vault->entries()[_sel];
  _editField = 0;
  _screen = EDIT;
  _dirty = true;
}

void Ui::saveEdit() {
  bool ok;
  if (_editIsNew) {
    ok = _vault->addEntry(_edit);
    if (ok) _sel = _vault->count() - 1;  // select the new entry
  } else {
    ok = _vault->updateEntry(_sel, _edit);
  }
  if (ok) {
    showMessage("Saved", 700, _editIsNew ? LIST : DETAIL);
  } else {
    showMessage("Save failed", 1200, EDIT);
  }
}

void Ui::toggleNetMode() {
  netcfg::Mode m = netcfg::mode();
  if (m == netcfg::MODE_AP) {
    netcfg::setMode(netcfg::MODE_STA);
    if (netcfg::staSsid().isEmpty())
      showMessage("Mode: STA\n(set WiFi in Web UI)", 1600, LIST);
    else
      showMessage("Mode: STA\n" + netcfg::staSsid(), 1400, LIST);
  } else {
    netcfg::setMode(netcfg::MODE_AP);
    showMessage("Mode: open AP", 1200, LIST);
  }
}

void Ui::doUnlock() {
  if (_input.isEmpty()) return;
  banner(_firstRun ? "Creating vault..." : "Unlocking...", TFT_YELLOW);
  bool ok = _vault->unlock(_input);
  // Scrub the typed password from RAM.
  for (size_t i = 0; i < _input.length(); ++i) _input[i] = 0;
  _input = "";
  if (ok) {
    _firstRun = false;
    _sel = 0;
    _scroll = 0;
    _screen = LIST;
    _dirty = true;
  } else {
    showMessage("Wrong password", 1200, UNLOCK);
  }
}

void Ui::toggleWeb() {
  if (_web->isRunning()) {
    _web->stop();
    _screen = LIST;
    _dirty = true;
  } else {
    banner(netcfg::mode() == netcfg::MODE_STA ? "Connecting WiFi..."
                                              : "Starting AP...",
           TFT_YELLOW);
    if (_web->start()) {
      _screen = WEB;
      _dirty = true;
    } else {
      showMessage("Web start failed", 1200, LIST);
    }
  }
}

void Ui::autoType(bool userAndPass) {
  const Entry& e = _vault->entries()[_sel];
  banner("Typing...", TFT_GREEN);
  if (userAndPass)
    autotype::typeUserPass(e.username, e.password);
  else
    autotype::typeString(e.password);
  showMessage("Done", 700, DETAIL);
}

void Ui::showMessage(const String& m, uint32_t ms, Screen ret) {
  _msg = m;
  _msgUntil = millis() + ms;
  _returnScreen = ret;
  _screen = MESSAGE;
  _dirty = true;
}

// ---------- rendering ----------

void Ui::banner(const String& text, uint16_t color) {
  auto& d = M5Cardputer.Display;
  d.fillScreen(TFT_BLACK);
  d.setTextSize(2);
  d.setTextColor(color, TFT_BLACK);
  d.setCursor(10, SCREEN_H / 2 - 8);
  d.print(text);
}

void Ui::render() {
  switch (_screen) {
    case UNLOCK: renderUnlock(); break;
    case LIST: renderList(); break;
    case DETAIL: renderDetail(); break;
    case EDIT: renderEdit(); break;
    case WEB: renderWeb(); break;
    case MESSAGE: {
      auto& d = M5Cardputer.Display;
      d.fillScreen(TFT_BLACK);
      d.setTextSize(2);
      d.setTextColor(TFT_WHITE, TFT_BLACK);
      d.setCursor(8, 40);
      d.print(_msg);
      break;
    }
  }
}

void Ui::renderUnlock() {
  auto& d = M5Cardputer.Display;
  d.fillScreen(TFT_BLACK);
  d.setTextSize(2);
  d.setTextColor(TFT_CYAN, TFT_BLACK);
  d.setCursor(6, 8);
  d.print("Password Vault");

  d.setTextSize(1);
  d.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
  d.setCursor(6, 40);
  d.print(_firstRun ? "Set a master password:" : "Master password:");

  // masked input
  String masked;
  for (size_t i = 0; i < _input.length(); ++i) masked += '*';
  d.setTextSize(2);
  d.setTextColor(TFT_WHITE, TFT_BLACK);
  d.setCursor(6, 58);
  d.print(fit(masked, 19));

  d.setTextSize(1);
  d.setTextColor(TFT_DARKGREY, TFT_BLACK);
  d.setCursor(6, SCREEN_H - 12);
  d.print("Type password, then ENTER");
}

void Ui::renderList() {
  auto& d = M5Cardputer.Display;
  d.fillScreen(TFT_BLACK);

  d.setTextSize(2);
  d.setTextColor(TFT_CYAN, TFT_BLACK);
  d.setCursor(4, 2);
  d.print("Vault");

  d.setTextSize(1);
  // Top-right: web status + configured network mode.
  bool sta = netcfg::mode() == netcfg::MODE_STA;
  if (_web->isRunning()) {
    d.setTextColor(TFT_GREEN, TFT_BLACK);
    d.setCursor(160, 4);
    d.print(_web->isAp() ? "WEB:AP" : "WEB:STA");
  } else {
    d.setTextColor(TFT_DARKGREY, TFT_BLACK);
    d.setCursor(160, 4);
    d.print(sta ? "web/sta" : "web/ap ");
  }

  const auto& entries = _vault->entries();
  const int top = 24;
  const int rowH = 18;
  const int visible = (SCREEN_H - top - 12) / rowH;  // ~5 rows

  if (entries.empty()) {
    d.setTextSize(1);
    d.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    d.setCursor(6, 50);
    d.print("No entries yet.");
    d.setCursor(6, 64);
    d.print("Press 'a' to add one here,");
    d.setCursor(6, 76);
    d.print("or 'w' for the Web UI.");
  } else {
    if (_sel < _scroll) _scroll = _sel;
    if (_sel >= _scroll + visible) _scroll = _sel - visible + 1;

    for (int i = _scroll; i < (int)entries.size() && i < _scroll + visible; ++i) {
      int y = top + (i - _scroll) * rowH;
      if (i == _sel) {
        d.fillRoundRect(2, y - 1, SCREEN_W - 4, rowH, 3, TFT_BLUE);
        d.setTextColor(TFT_WHITE, TFT_BLUE);
      } else {
        d.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
      }
      d.setTextSize(2);
      d.setCursor(8, y);
      String title = entries[i].title.isEmpty() ? "(untitled)" : entries[i].title;
      d.print(fit(title, 18));
    }
  }

  d.setTextSize(1);
  d.setTextColor(TFT_DARKGREY, TFT_BLACK);
  d.setCursor(4, SCREEN_H - 10);
  d.print(";/. move ENT open a add w web l lock");
}

void Ui::renderDetail() {
  auto& d = M5Cardputer.Display;
  const Entry& e = _vault->entries()[_sel];
  d.fillScreen(TFT_BLACK);

  d.setTextSize(2);
  d.setTextColor(TFT_CYAN, TFT_BLACK);
  d.setCursor(4, 2);
  d.print(fit(e.title.isEmpty() ? "(untitled)" : e.title, 19));

  d.setTextSize(1);
  int y = 26;
  auto line = [&](const char* label, const String& val, uint16_t col) {
    d.setTextColor(TFT_DARKGREY, TFT_BLACK);
    d.setCursor(4, y);
    d.print(label);
    d.setTextColor(col, TFT_BLACK);
    d.print(fit(val, 34));
    y += 12;
  };
  line("user: ", e.username, TFT_WHITE);
  line("pass: ", _showPass ? e.password : String("**********"), TFT_YELLOW);
  if (e.url.length()) line("url:  ", e.url, TFT_WHITE);
  if (e.notes.length()) line("note: ", e.notes, TFT_WHITE);

  if (_deleteArmed) {
    d.setTextColor(TFT_RED, TFT_BLACK);
    d.setCursor(4, SCREEN_H - 22);
    d.print("Delete this entry? y = yes, any = no");
  }

  d.setTextColor(TFT_DARKGREY, TFT_BLACK);
  d.setCursor(4, SCREEN_H - 10);
  d.print("ENT pass u usr+pass s show e edit d del ` back");
}

void Ui::renderEdit() {
  auto& d = M5Cardputer.Display;
  d.fillScreen(TFT_BLACK);

  d.setTextSize(2);
  d.setTextColor(TFT_CYAN, TFT_BLACK);
  d.setCursor(4, 2);
  d.print(_editIsNew ? "New entry" : "Edit entry");

  const char* labels[] = {"Title", "User ", "Pass ", "URL  ", "Notes"};
  const String* vals[] = {&_edit.title, &_edit.username, &_edit.password,
                          &_edit.url, &_edit.notes};
  d.setTextSize(1);
  int y = 26;
  for (int i = 0; i < 5; ++i) {
    bool active = (i == _editField);
    d.setTextColor(active ? TFT_YELLOW : TFT_DARKGREY, TFT_BLACK);
    d.setCursor(4, y);
    d.print(labels[i]);
    d.print(": ");
    d.setTextColor(active ? TFT_WHITE : TFT_LIGHTGREY, TFT_BLACK);
    // Active field shows its tail (+ caret); others are simply truncated.
    d.print(active ? fitTail(*vals[i] + "_", 32) : fit(*vals[i], 32));
    y += 16;
  }

  d.setTextColor(TFT_DARKGREY, TFT_BLACK);
  d.setCursor(4, SCREEN_H - 10);
  d.print("TAB next  ENT save  ` cancel");
}

void Ui::renderWeb() {
  auto& d = M5Cardputer.Display;
  d.fillScreen(TFT_BLACK);

  d.setTextSize(2);
  d.setTextColor(TFT_GREEN, TFT_BLACK);
  d.setCursor(4, 2);
  d.print("Web Manager");

  d.setTextSize(1);
  int y = 28;
  auto line = [&](const char* label, const String& val, uint16_t col) {
    d.setTextColor(TFT_DARKGREY, TFT_BLACK);
    d.setCursor(4, y);
    d.print(label);
    d.setTextColor(col, TFT_BLACK);
    d.print(val);
    y += 14;
  };
  if (_web->isAp()) {
    line("Mode:  ", "Open AP (no WiFi pw)", TFT_WHITE);
    line("WiFi:  ", _web->ssid(), TFT_WHITE);
  } else {
    line("Mode:  ", "Joined WiFi", TFT_WHITE);
    line("WiFi:  ", _web->ssid(), TFT_WHITE);
  }
  line("URL:   ", "http://" + _web->ip(), TFT_CYAN);
  line("PIN:   ", _web->pin(), TFT_YELLOW);

  d.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
  d.setCursor(4, y + 4);
  d.print("Connect, open URL, enter PIN.");

  d.setTextColor(TFT_DARKGREY, TFT_BLACK);
  d.setCursor(4, SCREEN_H - 10);
  d.print("w stop web   ` back to list");
}
