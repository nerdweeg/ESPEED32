#include "fault_log.h"
#include <Arduino.h>
#include <Preferences.h>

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
}
