// Temporary U5 application, Gateway 3 only. No OTA receiver or filesystem.
#include <Arduino.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <esp_http_server.h>
#include <esp_ota_ops.h>
#include <esp_flash.h>
#include <nvs_flash.h>
#include "Listen.h"

extern "C" const char ahrmaMigration013[] = "AHRMA-G3-U5-013-34865D221BF0";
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
  // Match the known original WiFi 2.2 layout. This is not a signature.
  constexpr char route[]="/Firmware/WiFiWithMac/";
  char found[sizeof(route)];
  if (esp_partition_read(previous,0x70c,found,sizeof(found))!=ESP_OK ||
      memcmp(found,route,sizeof(route))) return false;
  char version[4];
  if (esp_partition_read(previous,0x749,version,sizeof(version))!=ESP_OK ||
      memcmp(version,"2.2",sizeof(version))) return false;
  // IDF checks the app before changing otadata. Never write either app.
  if (esp_ota_set_boot_partition(previous)!=ESP_OK) return false;
  auto boot=esp_ota_get_boot_partition();
  return boot && boot->address==previous->address;
}

esp_err_t report(httpd_req_t* req) {
  httpd_resp_set_type(req,"application/json");
  httpd_resp_set_hdr(req,"Cache-Control","no-store");
  char head[144];
  snprintf(head,sizeof(head),"{\"build\":\"%s\",\"uptime_ms\":%lu,\"return_slot\":%lu,\"rows\":[",
           ahrmaMigration013,(unsigned long)millis(),(unsigned long)returnSlot);
  if (httpd_resp_sendstr_chunk(req,head)!=ESP_OK) return ESP_FAIL;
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
  uri.uri="/listen013";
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
  if (!armed || !nvsReady) return;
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
