#include "vault.h"

#include <ArduinoJson.h>
#include <LittleFS.h>
#include <string.h>

#include "config.h"
#include "crypto.h"

bool Vault::begin() {
  // format-on-fail so a brand-new device comes up with a usable filesystem.
  return LittleFS.begin(true);
}

bool Vault::exists() { return LittleFS.exists(VAULT_PATH); }

void Vault::lock() {
  // Best-effort scrub of sensitive material from RAM.
  memset(_key, 0, sizeof(_key));
  for (auto& e : _entries) {
    for (String* s : {&e.title, &e.username, &e.password, &e.url, &e.notes}) {
      for (size_t i = 0; i < s->length(); ++i) (*s)[i] = 0;
    }
  }
  _entries.clear();
  _entries.shrink_to_fit();
  _unlocked = false;
}

size_t Vault::buildAad(uint8_t* out, const uint8_t* iv) const {
  // AAD binds the header (magic|version|salt|iterations|iv) to the ciphertext so
  // none of it can be swapped without failing authentication.
  size_t n = 0;
  memcpy(out + n, VAULT_MAGIC, 4);
  n += 4;
  out[n++] = VAULT_VERSION;
  memcpy(out + n, _salt, crypto::SALT_LEN);
  n += crypto::SALT_LEN;
  memcpy(out + n, &_iterations, sizeof(_iterations));
  n += sizeof(_iterations);
  memcpy(out + n, iv, crypto::IV_LEN);
  n += crypto::IV_LEN;
  return n;
}

String Vault::serializeEntries() const {
  JsonDocument doc;
  JsonArray arr = doc.to<JsonArray>();
  for (const auto& e : _entries) {
    JsonObject o = arr.add<JsonObject>();
    o["t"] = e.title;
    o["u"] = e.username;
    o["p"] = e.password;
    o["l"] = e.url;
    o["n"] = e.notes;
  }
  String out;
  serializeJson(doc, out);
  return out;
}

bool Vault::parseEntries(const String& json) {
  JsonDocument doc;
  if (deserializeJson(doc, json) != DeserializationError::Ok) return false;
  _entries.clear();
  for (JsonObject o : doc.as<JsonArray>()) {
    Entry e;
    e.title = o["t"] | "";
    e.username = o["u"] | "";
    e.password = o["p"] | "";
    e.url = o["l"] | "";
    e.notes = o["n"] | "";
    _entries.push_back(e);
  }
  return true;
}

bool Vault::unlock(const String& master) {
  if (!exists()) {
    // First run: create a fresh empty vault protected by this password.
    crypto::randomBytes(_salt, crypto::SALT_LEN);
    _iterations = PBKDF2_ITERS;
    if (!crypto::deriveKey(master, _salt, crypto::SALT_LEN, _iterations, _key,
                           crypto::KEY_LEN)) {
      return false;
    }
    _entries.clear();
    _unlocked = true;
    if (!save()) {
      lock();
      return false;
    }
    return true;
  }
  return decryptAndLoad(master);
}

bool Vault::decryptAndLoad(const String& master) {
  File f = LittleFS.open(VAULT_PATH, "r");
  if (!f) return false;

  char magic[4];
  uint8_t version;
  uint8_t iv[crypto::IV_LEN];
  uint8_t tag[crypto::TAG_LEN];
  uint32_t ptLen = 0;

  bool ok = f.read(reinterpret_cast<uint8_t*>(magic), 4) == 4;
  ok = ok && (memcmp(magic, VAULT_MAGIC, 4) == 0);
  ok = ok && f.read(&version, 1) == 1;
  ok = ok && f.read(_salt, crypto::SALT_LEN) == (int)crypto::SALT_LEN;
  ok = ok && f.read(reinterpret_cast<uint8_t*>(&_iterations),
                    sizeof(_iterations)) == (int)sizeof(_iterations);
  ok = ok && f.read(iv, crypto::IV_LEN) == (int)crypto::IV_LEN;
  ok = ok && f.read(tag, crypto::TAG_LEN) == (int)crypto::TAG_LEN;
  ok = ok && f.read(reinterpret_cast<uint8_t*>(&ptLen), sizeof(ptLen)) ==
                 (int)sizeof(ptLen);
  if (!ok) {
    f.close();
    return false;
  }

  std::vector<uint8_t> ct(ptLen);
  bool readOk = ptLen == 0 || f.read(ct.data(), ptLen) == (int)ptLen;
  f.close();
  if (!readOk) return false;

  uint8_t key[crypto::KEY_LEN];
  if (!crypto::deriveKey(master, _salt, crypto::SALT_LEN, _iterations, key,
                         crypto::KEY_LEN)) {
    return false;
  }

  uint8_t aad[64];
  size_t aadLen = buildAad(aad, iv);

  std::vector<uint8_t> pt(ptLen);
  bool dec = crypto::gcmDecrypt(key, iv, aad, aadLen, ct.data(), ptLen, tag,
                                pt.data());
  if (!dec) {
    memset(key, 0, sizeof(key));
    return false;  // wrong master password or corrupted vault
  }

  String json;
  json.reserve(ptLen + 1);
  for (uint32_t i = 0; i < ptLen; ++i) json += (char)pt[i];
  memset(pt.data(), 0, pt.size());

  if (!parseEntries(json)) {
    memset(key, 0, sizeof(key));
    return false;
  }
  memcpy(_key, key, crypto::KEY_LEN);
  memset(key, 0, sizeof(key));
  _unlocked = true;
  return true;
}

bool Vault::save() {
  if (!_unlocked) return false;

  String json = serializeEntries();
  uint32_t ptLen = json.length();

  uint8_t iv[crypto::IV_LEN];
  crypto::randomBytes(iv, crypto::IV_LEN);

  uint8_t aad[64];
  size_t aadLen = buildAad(aad, iv);

  std::vector<uint8_t> ct(ptLen);
  uint8_t tag[crypto::TAG_LEN];
  if (!crypto::gcmEncrypt(_key, iv, aad, aadLen,
                          reinterpret_cast<const uint8_t*>(json.c_str()), ptLen,
                          ct.data(), tag)) {
    return false;
  }

  // Write to a temp file first, then rename, so a crash mid-write can't corrupt
  // an existing vault.
  const char* tmp = VAULT_PATH ".tmp";
  File f = LittleFS.open(tmp, "w");
  if (!f) return false;

  uint8_t version = VAULT_VERSION;
  bool ok = f.write(reinterpret_cast<const uint8_t*>(VAULT_MAGIC), 4) == 4;
  ok = ok && f.write(&version, 1) == 1;
  ok = ok && f.write(_salt, crypto::SALT_LEN) == crypto::SALT_LEN;
  ok = ok && f.write(reinterpret_cast<uint8_t*>(&_iterations),
                     sizeof(_iterations)) == sizeof(_iterations);
  ok = ok && f.write(iv, crypto::IV_LEN) == crypto::IV_LEN;
  ok = ok && f.write(tag, crypto::TAG_LEN) == crypto::TAG_LEN;
  ok = ok && f.write(reinterpret_cast<uint8_t*>(&ptLen), sizeof(ptLen)) ==
                 sizeof(ptLen);
  if (ok && ptLen > 0) ok = f.write(ct.data(), ptLen) == ptLen;
  f.close();

  if (!ok) {
    LittleFS.remove(tmp);
    return false;
  }
  LittleFS.remove(VAULT_PATH);
  return LittleFS.rename(tmp, VAULT_PATH);
}

bool Vault::addEntry(const Entry& e) {
  if (!_unlocked) return false;
  _entries.push_back(e);
  if (!save()) {
    _entries.pop_back();
    return false;
  }
  return true;
}

bool Vault::updateEntry(size_t idx, const Entry& e) {
  if (!_unlocked || idx >= _entries.size()) return false;
  Entry prev = _entries[idx];
  _entries[idx] = e;
  if (!save()) {
    _entries[idx] = prev;
    return false;
  }
  return true;
}

bool Vault::removeEntry(size_t idx) {
  if (!_unlocked || idx >= _entries.size()) return false;
  Entry prev = _entries[idx];
  _entries.erase(_entries.begin() + idx);
  if (!save()) {
    _entries.insert(_entries.begin() + idx, prev);
    return false;
  }
  return true;
}

bool Vault::changeMaster(const String& newMaster) {
  if (!_unlocked) return false;
  uint8_t newSalt[crypto::SALT_LEN];
  uint8_t newKey[crypto::KEY_LEN];
  crypto::randomBytes(newSalt, crypto::SALT_LEN);
  uint32_t iters = PBKDF2_ITERS;
  if (!crypto::deriveKey(newMaster, newSalt, crypto::SALT_LEN, iters, newKey,
                         crypto::KEY_LEN)) {
    return false;
  }
  // Swap in the new key/salt, persist, roll back on failure.
  uint8_t oldKey[crypto::KEY_LEN];
  uint8_t oldSalt[crypto::SALT_LEN];
  uint32_t oldIters = _iterations;
  memcpy(oldKey, _key, crypto::KEY_LEN);
  memcpy(oldSalt, _salt, crypto::SALT_LEN);

  memcpy(_key, newKey, crypto::KEY_LEN);
  memcpy(_salt, newSalt, crypto::SALT_LEN);
  _iterations = iters;
  memset(newKey, 0, sizeof(newKey));

  if (!save()) {
    memcpy(_key, oldKey, crypto::KEY_LEN);
    memcpy(_salt, oldSalt, crypto::SALT_LEN);
    _iterations = oldIters;
    return false;
  }
  return true;
}
