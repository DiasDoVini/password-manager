#pragma once
#include <Arduino.h>

// Thin wrappers around mbedTLS for the primitives the vault needs:
//   - PBKDF2-HMAC-SHA256 for key derivation
//   - AES-256-GCM for authenticated encryption
//   - the hardware RNG for salts/IVs
namespace crypto {

constexpr size_t SALT_LEN = 16;
constexpr size_t IV_LEN   = 12;  // 96-bit nonce, standard for GCM
constexpr size_t TAG_LEN  = 16;  // 128-bit auth tag
constexpr size_t KEY_LEN  = 32;  // AES-256

// Fill buf with cryptographically secure random bytes (ESP32 hardware RNG).
void randomBytes(uint8_t* buf, size_t len);

// Derive a KEY_LEN key from a password using PBKDF2-HMAC-SHA256.
// Returns true on success.
bool deriveKey(const String& password, const uint8_t* salt, size_t saltLen,
               uint32_t iterations, uint8_t* outKey, size_t keyLen);

// AES-256-GCM encrypt. ciphertext must have room for ptLen bytes, tag TAG_LEN.
bool gcmEncrypt(const uint8_t* key, const uint8_t* iv,
                const uint8_t* aad, size_t aadLen,
                const uint8_t* plaintext, size_t ptLen,
                uint8_t* ciphertext, uint8_t* tag);

// AES-256-GCM decrypt with tag verification. Returns false if the tag does not
// verify (wrong key / tampered data). plaintext must have room for ctLen bytes.
bool gcmDecrypt(const uint8_t* key, const uint8_t* iv,
                const uint8_t* aad, size_t aadLen,
                const uint8_t* ciphertext, size_t ctLen,
                const uint8_t* tag, uint8_t* plaintext);

}  // namespace crypto
