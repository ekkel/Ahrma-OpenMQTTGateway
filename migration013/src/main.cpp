// Temporary U5 application, Gateway 3 only. No OTA receiver or filesystem.
#include <Arduino.h>
#include <WiFi.h>
#include <esp_timer.h>
#include <mbedtls/sha256.h>
#include <esp_wifi.h>
#include <esp_http_server.h>
#include <esp_ota_ops.h>
#include <esp_flash.h>
#include <nvs_flash.h>
#include "Listen.h"

extern "C" const char ahrmaMigration015[] = "AHRMA-G3-U5-015-34865D221BF0";
extern "C" bool verifyRollbackLater() { return true; }
extern "C" esp_err_t __real_nvs_flash_init();
static bool nvsReady;
extern "C" esp_err_t __wrap_nvs_flash_init() {
  // Avoid Arduino's erase-and-retry on incompatible legacy storage.
  esp_err_t result = __real_nvs_flash_init();
  nvsReady = result == ESP_OK;
  return nvsReady ? ESP_OK : ESP_FAIL;
}

namespace {
bool armed, wifiStarted;
uint32_t returnSlot;
httpd_handle_t server;
uint32_t lastTry;
constexpr uint32_t limitMs = 15UL*60*1000;

// Exact esp32dev-ble-datatest v1.9.1 app, excluding unused slot bytes.
bool matchesOmg191(const esp_partition_t* previous) {
  constexpr uint32_t length = 1747664;
  static constexpr uint8_t expected[32] = {
    0x46, 0xdf, 0x23, 0x9e, 0x32, 0x78, 0xb6, 0x1b,
    0xd1, 0x6c, 0xdf, 0x87, 0x45, 0xd7, 0x92, 0x41,
    0x76, 0x00, 0x4a, 0xb7, 0x8e, 0x20, 0x6a, 0xa6,
    0x74, 0x01, 0x95, 0x20, 0x93, 0x7e, 0xbf, 0xa8
  };
  if (!previous || previous->size < length) return false;
  mbedtls_sha256_context ctx;
  mbedtls_sha256_init(&ctx);
  bool ok = mbedtls_sha256_starts(&ctx, 0) == 0;
  uint8_t block[1024], hash[32];
  for (uint32_t pos = 0; ok && pos < length;) {
    size_t n = length - pos;
    if (n > sizeof(block)) n = sizeof(block);
    ok = esp_partition_read(previous, pos, block, n) == ESP_OK &&
         mbedtls_sha256_update(&ctx, block, n) == 0;
    pos += n;
    if (pos % 65536 == 0) delay(1);
  }
  ok = ok && mbedtls_sha256_finish(&ctx, hash) == 0;
  mbedtls_sha256_free(&ctx);
  return ok && memcmp(hash, expected, sizeof(hash)) == 0;
}

bool prepareReturn() {
  if (!listen013::approved()) return false;
  uint32_t size = 0;
  if (esp_flash_get_size(nullptr,&size)!=ESP_OK || size!=0x1000000) return false;
  auto app=esp_ota_get_running_partition();
  if (!app) return false;
  auto previous=esp_ota_get_next_update_partition(app);
  auto slot=[](const esp_partition_t* p) -> int {
    if (!p || p->size!=0x640000) return -1;
    if (p->subtype==ESP_PARTITION_SUBTYPE_APP_OTA_0 && p->address==0x10000) return 0;
    if (p->subtype==ESP_PARTITION_SUBTYPE_APP_OTA_1 && p->address==0x650000) return 1;
    return -1;
  };
  if (slot(app)<0 || slot(previous)<0 || slot(app)==slot(previous)) return false;
  returnSlot=slot(previous);
  if (!matchesOmg191(previous)) return false;
  // IDF checks the app before changing otadata. Never write either app.
  if (esp_ota_set_boot_partition(previous)!=ESP_OK) return false;
  auto boot=esp_ota_get_boot_partition();
  return boot && boot->address==previous->address;
}

esp_err_t report(httpd_req_t* req) {
  httpd_resp_set_type(req,"application/json");
  httpd_resp_set_hdr(req,"Cache-Control","no-store");
  char head[192];
  snprintf(head,sizeof(head),"{\"build\":\"%s\",\"uptime_ms\":%lu,\"return_slot\":%lu,\"return_to\":\"OMG-v1.9.1\",\"early\":",
           ahrmaMigration015,(unsigned long)millis(),(unsigned long)returnSlot);
  if (httpd_resp_sendstr_chunk(req,head)!=ESP_OK) return ESP_FAIL;
  if (httpd_resp_sendstr_chunk(req,listen013::early)!=ESP_OK ||
      httpd_resp_sendstr_chunk(req,",\"rows\":[")!=ESP_OK) return ESP_FAIL;
  unsigned count=listen013::published.load();
  for (unsigned i=0;i<count;++i) {
    if (i && httpd_resp_sendstr_chunk(req,",")!=ESP_OK) return ESP_FAIL;
    if (httpd_resp_sendstr_chunk(req,listen013::rows[i])!=ESP_OK) return ESP_FAIL;
  }
  if (httpd_resp_sendstr_chunk(req,"]}")!=ESP_OK) return ESP_FAIL;
  return httpd_resp_send_chunk(req,nullptr,0);
}

void startReport() {
  httpd_config_t cfg=HTTPD_DEFAULT_CONFIG();
  cfg.server_port=8080;
  cfg.send_wait_timeout=2;
  cfg.recv_wait_timeout=2;
  if (httpd_start(&server,&cfg)!=ESP_OK) { server=nullptr; return; }
  httpd_uri_t uri{};
  uri.uri="/listen015";
  uri.method=HTTP_GET;
  uri.handler=report;
  if (httpd_register_uri_handler(server,&uri)!=ESP_OK) {
    httpd_stop(server);
    server=nullptr;
  }
}
}

void setup() {
  armed=prepareReturn();
  if (!armed) return;
  // Independent of the Arduino loop. Keep the loop deadline as a fallback.
  esp_timer_create_args_t timerArgs{};
  timerArgs.callback = [](void*) { esp_restart(); };
  timerArgs.name = "return015";
  static esp_timer_handle_t timer;
  const uint32_t elapsed = millis();
  if (elapsed >= limitMs) { esp_restart(); return; }
  if (esp_timer_create(&timerArgs, &timer) == ESP_OK)
    esp_timer_start_once(timer, uint64_t(limitMs - elapsed) * 1000);
  listen013::observeStart();
  if (!nvsReady) return;
  if (!WiFi.mode(WIFI_STA) || esp_wifi_set_storage(WIFI_STORAGE_RAM)!=ESP_OK) return;
  wifiStarted=true;
  esp_wifi_connect(); // Use loaded station profile only. No AP or credentials in image.
  lastTry=millis();
}

void loop() {
  if (!armed) { delay(1000); return; }
  if (millis()>=limitMs) esp_restart();
  if (!nvsReady) { delay(100); return; }
  listen013::poll();
  if (!wifiStarted) { delay(2); return; }
  if (WiFi.status()==WL_CONNECTED) {
    if (!server) startReport();
  } else if (millis()-lastTry>=15000) {
    lastTry=millis();
    esp_wifi_connect();
  }
  delay(2);
}
