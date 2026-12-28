#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

// =============================================================================
// Ratspeak Core / rsReticulumLite + rsLXMFLite FFI Integration Header
// =============================================================================
// Drop precompiled ESP32-S3 Rust archives (librs_reticulum_lite.a and
// librs_lxmf_lite.a) from ratspeak/ratspeak-handheld into lib/ratspeak_lite/
// and uncomment -DUSE_RATSPEAK_LITE_FFI=1 in platformio.ini for full
// cryptographic Ed25519/X25519 LXMF messaging with Ratspeak Core & Messenger.
// =============================================================================

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*rs_tx_frame_cb_t)(const uint8_t* frame, size_t len, void* user_ctx);
typedef void (*rs_rx_lxmf_cb_t)(const char* sender_hex, const char* sender_name,
                                const char* body, uint32_t timestamp, void* user_ctx);

#ifdef USE_RATSPEAK_LITE_FFI
bool rs_lite_init(const char* display_name, const uint8_t* identity_64b,
                  rs_tx_frame_cb_t tx_cb, rs_rx_lxmf_cb_t rx_cb, void* user_ctx);
void rs_lite_on_rx_frame(const uint8_t* frame, size_t len);
bool rs_lite_send_announce(void);
bool rs_lite_send_lxmf(const char* dest_hex, const char* text);
void rs_lite_tick(uint32_t now_ms);
void rs_lite_get_address_hex(char* out_buf, size_t buf_len);
#endif

#ifdef __cplusplus
}
#endif
