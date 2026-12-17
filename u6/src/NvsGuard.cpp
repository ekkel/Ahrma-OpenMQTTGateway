// Both initArduino() and NimBLEDevice::init() would otherwise try to format
// the default NVS on these two errors, including before setup() runs.
// This is NOT a general flash write lock. Verify wrapping in the final ELF.
#include <nvs_flash.h>

extern "C" esp_err_t __real_nvs_flash_init(void);
extern "C" esp_err_t __wrap_nvs_flash_init(void) {
  const esp_err_t result = __real_nvs_flash_init();
  if (result == ESP_ERR_NVS_NO_FREE_PAGES || result == ESP_ERR_NVS_NEW_VERSION_FOUND)
    return ESP_FAIL;
  return result;
}
