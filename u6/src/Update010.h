#pragma once
#include <ahrma/Update010.h>
#include <mbedtls/pk.h>
#include <mbedtls/sha256.h>
#include <nvs.h>
#include "UpdateKey010.h"

// Arduino must not confirm a pending app before scanner + UART self-test.
extern "C" bool verifyRollbackLater() { return true; }

namespace u6ota {
using namespace update010;
#ifdef AHRMA_U6_ROLLBACK_TEST_011
// CI verifies this marker in the final app. No runtime switch or command.
__attribute__((used, retain)) static const char testMarker[] = "AHRMA-G1-ROLLBACK-TEST-011";
#endif
static Transfer transfer;
static Code reason = Ok;
static const esp_partition_t *running, *other;
static esp_ota_handle_t handle;
static uint8_t nonce[16], digest[32], elf[32], scratch[chunk];
static uint32_t restartAt, healthySince;
static bool openWrite;
struct TrialRecord {
  uint32_t target, previous;
  uint8_t expected[32], fallback[32];
  uint8_t started;
};
static TrialRecord record;
static bool journal(bool save) {
  nvs_handle_t h;
  if (nvs_open("ahrma010", NVS_READWRITE, &h) != ESP_OK) return false;
  esp_err_t err;
  if (save) err = nvs_set_blob(h, "trial", &record, sizeof(record));
  else err = nvs_erase_key(h, "trial");
  if (err == ESP_ERR_NVS_NOT_FOUND) err = ESP_OK;
  if (err == ESP_OK) err = nvs_commit(h);
  nvs_close(h);
  return err == ESP_OK;
}
static bool description(const esp_partition_t* p, uint8_t* out) {
  esp_app_desc_t d{};
  if (!p || esp_ota_get_partition_description(p, &d) != ESP_OK) return false;
  memcpy(out, d.app_elf_sha256, 32);
  return true;
}
static void lock(Code c) {
  reason = c;
  transfer.phase = Locked;
}
static void revert() {
  uint8_t previous[32];
  if (other->address != record.previous || !description(other, previous) ||
      memcmp(previous, record.fallback, 32)) return lock(Layout);
  // Only return to the exact app saved immediately before activation.
  if (esp_ota_set_boot_partition(other) != ESP_OK) return lock(Boot);
  esp_restart();
}
static void init(const esp_partition_t* app) {
  running = app;
  other = esp_ota_get_next_update_partition(app);
  if (!other || other->address != (app->address == 0x10000 ? 0x340000u : 0x10000u) ||
      other->size != capacity || !description(app, elf) ||
      app->subtype != (app->address == 0x10000 ? ESP_PARTITION_SUBTYPE_APP_OTA_0 : ESP_PARTITION_SUBTYPE_APP_OTA_1) ||
      other->subtype != (other->address == 0x10000 ? ESP_PARTITION_SUBTYPE_APP_OTA_0 : ESP_PARTITION_SUBTYPE_APP_OTA_1))
    return lock(Layout);
  nvs_handle_t h;
  esp_err_t err = nvs_open("ahrma010", NVS_READONLY, &h);
  size_t n = sizeof(record);
  if (err == ESP_OK) {
    err = nvs_get_blob(h, "trial", &record, &n);
    nvs_close(h);
  }
  if (err == ESP_ERR_NVS_NOT_FOUND) return;
  if (err != ESP_OK || n != sizeof(record)) return lock(Journal);
  if (app->address == record.previous && !memcmp(elf, record.fallback, 32)) {
    if (!journal(false)) return lock(Journal);
    reason = Reverted;
    return;
  }
  if (app->address != record.target || other->address != record.previous ||
      memcmp(elf, record.expected, 32)) return lock(Journal);
  if (record.started) return revert();
  record.started = 1;
  if (!journal(true)) return revert();
  transfer.phase = Trial;
}
static void resetTransfer(Code why) {
  if (openWrite) esp_ota_abort(handle);
  openWrite = false;
  transfer = Transfer{};
  reason = why;
  memset(digest, 0, sizeof(digest));
  esp_fill_random(nonce, sizeof(nonce));
}
static void tick(uint32_t now, bool healthy) {
  if (transfer.expired(now)) resetTransfer(Expired);
  if (transfer.phase == Restarting && now-restartAt >= 1500) esp_restart();
  if (transfer.phase != Trial) return;
#ifdef AHRMA_U6_ROLLBACK_TEST_011
  // Only after the normal trial journal and partition checks have succeeded.
  // Leave the actual 90 s recovery path, BLE, UART and watchdog untouched.
  healthy = false;
  reason = Health;
#endif
  if (!healthy) healthySince = 0;
  else if (!healthySince) healthySince = now;
  if (healthySince && now-healthySince >= 15000) {
    esp_ota_img_states_t state;
    if (esp_ota_get_state_partition(running, &state) == ESP_OK &&
        state == ESP_OTA_IMG_PENDING_VERIFY &&
        esp_ota_mark_app_valid_cancel_rollback() != ESP_OK) return revert();
    if (!journal(false)) return lock(Journal);
    resetTransfer(Ok);
  } else if (now >= 90000) revert();
}
static bool signedRequest(const uint8_t* p, size_t n) {
  uint8_t material[sizeof(role)+manifest], hash[32];
  // Retain a searchable role marker in the binary for the offline image gate.
  static const char* volatile marker = role;
  memcpy(material, marker, sizeof(role));
  memcpy(material+sizeof(role), p, manifest);
  if (mbedtls_sha256(material, sizeof(material), hash, 0)) return false;
  mbedtls_pk_context key;
  mbedtls_pk_init(&key);
  bool ok = !mbedtls_pk_parse_public_key(&key, updatePublicKey, sizeof(updatePublicKey)) &&
            !mbedtls_pk_verify(&key, MBEDTLS_MD_SHA256, hash, 32, p+manifest, n-manifest);
  mbedtls_pk_free(&key);
  return ok;
}
// Hash exactly the supplied app bytes as read back from the inactive slot.
static Code check(uint32_t size, const uint8_t* expected) {
  mbedtls_sha256_context ctx;
  mbedtls_sha256_init(&ctx);
  uint8_t hash[32];
  bool ok = !mbedtls_sha256_starts(&ctx, 0);
  for (uint32_t pos = 0; ok && pos < size;) {
    const size_t n = size-pos < chunk ? size-pos : chunk;
    ok = esp_partition_read(other, pos, scratch, n) == ESP_OK &&
         !mbedtls_sha256_update(&ctx, scratch, n);
    pos += n;
    if (!(pos % (chunk*64))) delay(1);
  }
  ok = ok && !mbedtls_sha256_finish(&ctx, hash);
  mbedtls_sha256_free(&ctx);
  if (!ok) return Flash;
  return memcmp(expected, hash, 32) ? Hash : Ok;
}
static Code activate() {
  record = TrialRecord{};
  record.target = other->address;
  record.previous = running->address;
  memcpy(record.fallback, elf, 32);
  if (!description(other, record.expected)) return Image;
  if (!journal(true)) return Journal;
  if (esp_ota_set_boot_partition(other) != ESP_OK) {
    if (!journal(false)) lock(Journal);
    return Boot;
  }
  transfer.phase = Restarting;
  restartAt = millis();
  return Ok;
}
static Code command(const uint8_t* p, size_t n) {
  if (!valid(p, n)) return Format;
  if (*p == Query) return Ok;
  if (transfer.phase == Trial || transfer.phase == Locked || transfer.phase == Restarting) return Busy;
  if (memcmp(p+1, nonce, 16)) return Nonce;
  const uint32_t pos = wire::get(p+17,4);
  if (*p == Cancel) {
    if (transfer.phase != Idle) resetTransfer(Cancelled);
    return Ok;
  }
  if (*p == Data) {
    const size_t bytes = n-header;
    Code c = transfer.block(pos, bytes);
    if (c != Ok) return c;
    if (pos < transfer.next) {
      if (esp_partition_read(other, pos, scratch, bytes) != ESP_OK) return Flash;
      if (memcmp(scratch, p+header, bytes)) return Conflict;
    } else {
      if (!pos && (p[header] != 0xe9 || p[header+12] || p[header+13] ||
          wire::get(p+header+32,4) != 0xabcd5432)) return Image;
      if (esp_ota_write(handle, p+header, bytes) != ESP_OK) {
        resetTransfer(Flash);
        return Flash;
      }
      transfer.next += bytes;
    }
    transfer.touched = millis();
    return Ok;
  }
  if (*p == Verify) {
    if (transfer.phase == Verified) return Ok;
    if (transfer.phase != Writing || transfer.next != transfer.size) return Incomplete;
    openWrite = false; // esp_ota_end consumes the handle even on validation failure.
    Code c = esp_ota_end(handle) == ESP_OK ? check(transfer.size, digest) : Image;
    if (c != Ok) resetTransfer(c);
    else {
      transfer.phase = Verified;
      transfer.touched = millis();
    }
    return c;
  }
  if (!signedRequest(p,n)) return Signature;
  const bool same = transfer.size == pos && !memcmp(digest, p+21, 32);
  if (*p == Activate) {
    if (transfer.phase != Verified || !same) return Incomplete;
    return activate();
  }
  if (transfer.phase != Idle)
    return *p == Begin && same && transfer.phase == Writing ? Ok : Busy;
  const auto* boot = esp_ota_get_boot_partition();
  if (!boot || boot->address != running->address) return Boot;
  if (*p == Restore) {
    const Code c = check(pos, p+21);
    return c == Ok ? activate() : c;
  }
  if (*p != Begin) return Format;
  if (esp_ota_begin(other, OTA_WITH_SEQUENTIAL_WRITES, &handle) != ESP_OK) return StartFailed;
  openWrite = true;
  transfer.phase = Writing;
  transfer.size = pos;
  transfer.touched = millis();
  memcpy(digest, p+21, 32);
  reason = Ok;
  return Ok;
}
static void respond(const wire::Frame& f, uart_port_t port, wire::Encoder& encoder) {
  uint8_t out[replySize]{};
  const Code code = command(f.payload, f.length);
  if (code != Ok && transfer.phase != Locked) reason = code;
  out[0] = code;
  out[1] = transfer.phase;
  out[2] = running->address == 0x10000 ? 0 : 1;
  out[3] = reason;
  wire::put(out+4, transfer.next, 4);
  memcpy(out+8,nonce,16);
  memcpy(out+24,elf,32);
  memcpy(out+56,digest,32);
  out[88] = 10;
  const size_t len = encoder.encode(response, f.session, f.sequence, out, sizeof(out));
  if (len) uart_write_bytes(port, encoder.wire, len);
}
} // namespace u6ota
