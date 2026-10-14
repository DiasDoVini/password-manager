#pragma once
#include <M5Cardputer.h>

#include "vault.h"
#include "webui.h"

// On-device UI state machine driven by the Cardputer keyboard + LCD.
//
// Navigation keys:
//   ;  = up        .  = down
//   Enter = select / auto-type      `  = back
class Ui {
 public:
  void begin(Vault* vault, WebUI* web);
  void update();  // call once per loop, after M5Cardputer.update()

 private:
  enum Screen { UNLOCK, LIST, DETAIL, EDIT, WEB, MESSAGE };

  Vault* _vault = nullptr;
  WebUI* _web = nullptr;

  Screen _screen = UNLOCK;
  Screen _returnScreen = LIST;
  bool _firstRun = false;

  String _input;      // master-password entry buffer
  int _sel = 0;       // selected list index
  int _scroll = 0;    // list scroll offset
  bool _showPass = false;
  bool _deleteArmed = false;  // DETAIL: waiting for delete confirmation

  // EDIT screen working state.
  Entry _edit;            // working copy being added/edited
  bool _editIsNew = false;
  int _editField = 0;     // 0=title 1=user 2=pass 3=url 4=notes

  String _msg;
  uint32_t _msgUntil = 0;
  bool _dirty = true;

  void handleKey(const Keyboard_Class::KeysState& ks);
  void handleEditKey(const Keyboard_Class::KeysState& ks);
  void doUnlock();
  void toggleWeb();
  void toggleNetMode();
  void autoType(bool userAndPass);
  void startEdit(bool isNew);
  void saveEdit();

  void render();
  void renderUnlock();
  void renderList();
  void renderDetail();
  void renderEdit();
  void renderWeb();
  void banner(const String& text, uint16_t color);
  void showMessage(const String& m, uint32_t ms, Screen ret);
};
