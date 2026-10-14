#pragma once
#include <Arduino.h>

#include <vector>

// A single stored credential.
struct Entry {
  String title;
  String username;
  String password;
  String url;
  String notes;
};

// The encrypted password vault.
//
// On-disk layout of VAULT_PATH (all little-endian):
//   magic[4] "PMV1"
//   version[1]
//   salt[16]
//   iterations[4]
//   iv[12]
//   tag[16]
//   ptLen[4]
//   ciphertext[ptLen]   (AES-256-GCM of the JSON entry array)
//
// The GCM auth tag doubles as master-password verification: if decryption fails
// the tag won't verify, so a wrong password is indistinguishable from tamper.
class Vault {
 public:
  // Mount the filesystem. Returns true on success.
  bool begin();

  // Whether a vault file already exists on flash.
  bool exists();

  // Unlock (or, if no vault exists yet, create a new empty vault protected by
  // this master password). Returns false on wrong password / error.
  bool unlock(const String& master);

  // Wipe the key and decrypted entries from RAM.
  void lock();
  bool isUnlocked() const { return _unlocked; }

  const std::vector<Entry>& entries() const { return _entries; }
  size_t count() const { return _entries.size(); }

  // Mutations (each persists immediately by re-encrypting the whole vault).
  bool addEntry(const Entry& e);
  bool updateEntry(size_t idx, const Entry& e);
  bool removeEntry(size_t idx);

  // Re-key the vault under a new master password.
  bool changeMaster(const String& newMaster);

  // Persist current entries to flash (re-encrypt). Called by the mutators.
  bool save();

 private:
  std::vector<Entry> _entries;
  uint8_t _key[32];
  uint8_t _salt[16];
  uint32_t _iterations = 0;
  bool _unlocked = false;

  bool decryptAndLoad(const String& master);
  String serializeEntries() const;
  bool parseEntries(const String& json);
  // Build the additional-authenticated-data blob bound to the ciphertext.
  size_t buildAad(uint8_t* out, const uint8_t* iv) const;
};
