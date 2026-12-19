#include "fault_log.h"
#include <Arduino.h>
#include <Preferences.h>
#include <esp_core_dump.h>
#include <esp_system.h>
#include "app_globals.h"

static constexpr const char* FAULT_LOG_NS = "fault_log";
static constexpr const char* FAULT_LOG_KEY = "v1";

struct FaultLogData {
  uint32_t boots;
  uint32_t counts[FAULT_LOG_COUNT];
};

static FaultLogData g_faultLog = {};
/* The recovery task records faults while Task1 may reset the log: keep each
 * update and its NVS write together so an older copy never overwrites a newer one. */
static SemaphoreHandle_t g_faultLogMutex = nullptr;

static void faultLogSaveLocked() {
  Preferences pref;
  if (!pref.begin(FAULT_LOG_NS, false)) return;
  pref.putBytes(FAULT_LOG_KEY, &g_faultLog, sizeof(g_faultLog));
  pref.end();
}

/* Restarts the firmware asks for itself (settings, OTA) are not faults: no counter */
static FaultLogCounter resetCauseCounter() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON:
    case ESP_RST_EXT:      return FAULT_LOG_RST_POWER;
    case ESP_RST_BROWNOUT: return FAULT_LOG_RST_BROWNOUT;
    case ESP_RST_PANIC:    return FAULT_LOG_RST_CRASH;
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT:      return FAULT_LOG_RST_WATCHDOG;
    default:               return FAULT_LOG_COUNT;
  }
}

static void faultLogLock() {
  if (g_faultLogMutex != nullptr) xSemaphoreTake(g_faultLogMutex, portMAX_DELAY);
}

static void faultLogUnlock() {
  if (g_faultLogMutex != nullptr) xSemaphoreGive(g_faultLogMutex);
}

void faultLogBegin() {
  if (g_faultLogMutex == nullptr) g_faultLogMutex = xSemaphoreCreateMutex();

  faultLogLock();
  Preferences pref;
  if (pref.begin(FAULT_LOG_NS, true)) {
    /* A missing or differently sized record (new install) starts from zero */
    if (pref.getBytesLength(FAULT_LOG_KEY) == sizeof(g_faultLog)) {
      pref.getBytes(FAULT_LOG_KEY, &g_faultLog, sizeof(g_faultLog));
    }
    pref.end();
  }
  if (g_faultLog.boots < UINT32_MAX) g_faultLog.boots++;
  FaultLogCounter cause = resetCauseCounter();
  if (cause < FAULT_LOG_COUNT && g_faultLog.counts[cause] < UINT32_MAX) g_faultLog.counts[cause]++;
  faultLogSaveLocked();
  faultLogUnlock();
}

void faultLogIncrement(FaultLogCounter counter) {
  if (counter >= FAULT_LOG_COUNT) return;
  faultLogLock();
  if (g_faultLog.counts[counter] < UINT32_MAX) g_faultLog.counts[counter]++;
  faultLogSaveLocked();
  faultLogUnlock();
}

uint32_t faultLogGet(FaultLogCounter counter) {
  return (counter < FAULT_LOG_COUNT) ? g_faultLog.counts[counter] : 0;
}

uint32_t faultLogBoots() {
  return g_faultLog.boots;
}

void faultLogReset() {
  faultLogLock();
  g_faultLog = {};
  g_faultLog.boots = 1;
  faultLogSaveLocked();
  faultLogUnlock();
  /* Erasing 64 KB stalls both cores with the last PWM duty latched. Skip it
   * with the trigger pulled; the old crash then just stays in the log. */
  if (g_escVar.trigger_norm == 0 && esp_core_dump_image_check() == ESP_OK) {
    esp_core_dump_image_erase();
  }
}

bool faultLogLastCrash(FaultLogCrash* crash) {
  if (crash == nullptr || esp_core_dump_image_check() != ESP_OK) return false;
  esp_core_dump_summary_t* summary = (esp_core_dump_summary_t*)malloc(sizeof(esp_core_dump_summary_t));
  if (summary == nullptr) return false;
  bool ok = esp_core_dump_get_summary(summary) == ESP_OK;
  if (ok) {
    snprintf(crash->task, sizeof(crash->task), "%.15s", summary->exc_task);
    crash->pc = summary->exc_pc;
    snprintf(crash->elfSha, sizeof(crash->elfSha), "%.*s",
             (int)min(sizeof(crash->elfSha) - 1, sizeof(summary->app_elf_sha256)), (const char*)summary->app_elf_sha256);
    crash->backtraceDepth = (uint8_t)min(summary->exc_bt_info.depth, (uint32_t)16);
    memcpy(crash->backtrace, summary->exc_bt_info.bt, sizeof(crash->backtrace));
  }
  free(summary);
  return ok;
}
