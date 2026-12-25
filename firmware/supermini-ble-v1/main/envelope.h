// SPDX-License-Identifier: GPL-3.0-or-later
// One ephemeral P-256 exchange per physical claim. Only ciphertext crosses GATT.
#pragma once
#include "mbedtls/platform_util.h"
enum { PUBLIC_BYTES = 65, SEALED_BYTES = 125 };
static uint8_t envelope[SEALED_BYTES];
static bool prepared;
static bool wrap_key(const uint8_t peer[PUBLIC_BYTES]) {
    static const uint8_t info[] = "SquareV1/Pair/1";
    uint8_t secret[32] = {0}, raw[32] = {0};
    size_t n = 0;
    bool ok = false;
    psa_key_id_t ephemeral = 0, aes = 0;
    psa_key_attributes_t attr = PSA_KEY_ATTRIBUTES_INIT;
    psa_key_derivation_operation_t op = PSA_KEY_DERIVATION_OPERATION_INIT;
#define TRY(x)                                                                                     \
    do {                                                                                           \
        if ((x) != PSA_SUCCESS)                                                                    \
            goto done;                                                                             \
    } while (0)
    if (peer[0] != 4)
        return false;
    psa_set_key_type(&attr, PSA_KEY_TYPE_ECC_KEY_PAIR(PSA_ECC_FAMILY_SECP_R1));
    psa_set_key_bits(&attr, 256);
    psa_set_key_usage_flags(&attr, PSA_KEY_USAGE_DERIVE);
    psa_set_key_algorithm(&attr, PSA_ALG_ECDH);
    TRY(psa_generate_key(&attr, &ephemeral));
    TRY(psa_export_public_key(ephemeral, envelope, PUBLIC_BYTES, &n));
    if (n != PUBLIC_BYTES)
        goto done;
    TRY(psa_raw_key_agreement(PSA_ALG_ECDH, ephemeral, peer, PUBLIC_BYTES, secret, sizeof secret,
                              &n));
    if (n != 32)
        goto done;
    TRY(psa_key_derivation_setup(&op, PSA_ALG_HKDF(PSA_ALG_SHA_256)));
    TRY(psa_key_derivation_input_bytes(&op, PSA_KEY_DERIVATION_INPUT_SALT, envelope, PUBLIC_BYTES));
    TRY(psa_key_derivation_input_bytes(&op, PSA_KEY_DERIVATION_INPUT_SECRET, secret,
                                       sizeof secret));
    TRY(psa_key_derivation_input_bytes(&op, PSA_KEY_DERIVATION_INPUT_INFO, info, sizeof info - 1));
    TRY(psa_key_derivation_output_bytes(&op, raw, sizeof raw));
    psa_reset_key_attributes(&attr);
    psa_set_key_type(&attr, PSA_KEY_TYPE_AES);
    psa_set_key_bits(&attr, 256);
    psa_set_key_usage_flags(&attr, PSA_KEY_USAGE_ENCRYPT);
    psa_set_key_algorithm(&attr, PSA_ALG_GCM);
    TRY(psa_import_key(&attr, raw, sizeof raw, &aes));
    esp_fill_random(envelope + 65, 12);
    TRY(psa_aead_encrypt(aes, PSA_ALG_GCM, envelope + 65, 12, info, sizeof info - 1, device_key, 32,
                         envelope + 77, 48, &n));
    ok = n == 48;
done:
    psa_key_derivation_abort(&op);
    psa_reset_key_attributes(&attr);
    if (ephemeral)
        psa_destroy_key(ephemeral);
    if (aes)
        psa_destroy_key(aes);
    mbedtls_platform_zeroize(secret, sizeof secret);
    mbedtls_platform_zeroize(raw, sizeof raw);
    if (!ok)
        mbedtls_platform_zeroize(envelope, sizeof envelope);
    return ok;
#undef TRY
}
