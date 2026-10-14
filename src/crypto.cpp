#include "crypto.h"

#include <esp_random.h>
#include <mbedtls/gcm.h>
#include <mbedtls/pkcs5.h>
#include <mbedtls/md.h>

void crypto::randomBytes(uint8_t* buf, size_t len) {
  // esp_fill_random() draws from the ESP32 hardware RNG (true entropy once the
  // RF subsystem / bootloader has seeded it, which is the case here).
  esp_fill_random(buf, len);
}

bool crypto::deriveKey(const String& password, const uint8_t* salt,
                       size_t saltLen, uint32_t iterations, uint8_t* outKey,
                       size_t keyLen) {
  // Classic PBKDF2 API: set up an HMAC md context, then run the KDF.
  mbedtls_md_context_t md_ctx;
  mbedtls_md_init(&md_ctx);
  const mbedtls_md_info_t* info = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
  int ret = mbedtls_md_setup(&md_ctx, info, /*hmac=*/1);
  if (ret == 0) {
    ret = mbedtls_pkcs5_pbkdf2_hmac(
        &md_ctx, reinterpret_cast<const unsigned char*>(password.c_str()),
        password.length(), salt, saltLen, iterations, keyLen, outKey);
  }
  mbedtls_md_free(&md_ctx);
  return ret == 0;
}

bool crypto::gcmEncrypt(const uint8_t* key, const uint8_t* iv,
                        const uint8_t* aad, size_t aadLen,
                        const uint8_t* plaintext, size_t ptLen,
                        uint8_t* ciphertext, uint8_t* tag) {
  mbedtls_gcm_context ctx;
  mbedtls_gcm_init(&ctx);
  int ret = mbedtls_gcm_setkey(&ctx, MBEDTLS_CIPHER_ID_AES, key, KEY_LEN * 8);
  if (ret == 0) {
    ret = mbedtls_gcm_crypt_and_tag(&ctx, MBEDTLS_GCM_ENCRYPT, ptLen, iv, IV_LEN,
                                    aad, aadLen, plaintext, ciphertext, TAG_LEN,
                                    tag);
  }
  mbedtls_gcm_free(&ctx);
  return ret == 0;
}

bool crypto::gcmDecrypt(const uint8_t* key, const uint8_t* iv,
                        const uint8_t* aad, size_t aadLen,
                        const uint8_t* ciphertext, size_t ctLen,
                        const uint8_t* tag, uint8_t* plaintext) {
  mbedtls_gcm_context ctx;
  mbedtls_gcm_init(&ctx);
  int ret = mbedtls_gcm_setkey(&ctx, MBEDTLS_CIPHER_ID_AES, key, KEY_LEN * 8);
  if (ret == 0) {
    ret = mbedtls_gcm_auth_decrypt(&ctx, ctLen, iv, IV_LEN, aad, aadLen, tag,
                                   TAG_LEN, ciphertext, plaintext);
  }
  mbedtls_gcm_free(&ctx);
  return ret == 0;  // nonzero => auth failure (wrong password / corruption)
}
