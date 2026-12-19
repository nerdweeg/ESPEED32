#include "task_monitor.h"
#include <Arduino.h>
#include "app_globals.h"
#include "fault_log.h"

/* Without these the Task1 run time counter stays at 0, and every boot would
 * record a UI stall that never happened. */
#if !defined(CONFIG_FREERTOS_USE_TRACE_FACILITY) || !defined(CONFIG_FREERTOS_GENERATE_RUN_TIME_STATS)
#error "The UI stall check needs FreeRTOS run time statistics"
#endif

static constexpr uint32_t CHECK_INTERVAL_MS = 500;
static constexpr uint32_t STALL_MS = 10000;       /* Well above the longest delay() in the UI (3 s) */
static constexpr uint32_t VIN_SETTLE_MS = 2000;   /* Let the Vin filter fill after boot */
static constexpr uint32_t CYCLE_IGNORE_US = 1000000UL;  /* Longer gaps are soft sleep, where Task2 is suspended */

/* Written by Task2 only; aligned 32-bit and 16-bit accesses are atomic */
static volatile uint32_t g_controlCycles = 0;
static volatile uint32_t g_worstCycleUs = 0;
static volatile uint16_t g_minVin_mV = 0;

struct StallWatch {
  uint32_t lastProgress;
  uint32_t lastChangeMs;
  bool recorded;  /* Once per boot is enough, and it bounds the flash writes */
};

static void checkStall(StallWatch& watch, uint32_t progress, uint32_t now, FaultLogCounter counter) {
  if (progress != watch.lastProgress) {
    watch.lastProgress = progress;
    watch.lastChangeMs = now;
    return;
  }
  if (!watch.recorded && now - watch.lastChangeMs >= STALL_MS) {
    watch.recorded = true;
    faultLogIncrement(counter);
  }
}

static void taskMonitorCheck() {
  static StallWatch ui = {};
  static StallWatch motor = {};

  uint32_t now = millis();
  if (Task1 == nullptr || Task2 == nullptr) return;

  /* Task1 polls with short delays everywhere, so its CPU time always grows. It
   * stands still only while the task is blocked for good. A UI task that spins
   * instead starves the idle task, which the default task watchdog catches. */
  TaskStatus_t status;
  vTaskGetInfo(Task1, &status, pdFALSE, eReady);
  checkStall(ui, (uint32_t)status.ulRunTimeCounter, now, FAULT_LOG_STALL_UI);

  if (eTaskGetState(Task2) == eSuspended) {
    motor.lastChangeMs = now;  /* Soft sleep */
  } else {
    checkStall(motor, g_controlCycles, now, FAULT_LOG_STALL_MOTOR);
  }
}

/* Own task, so a stuck WiFiTask or UI task cannot stop the checks */
static void taskMonitorTaskCode(void* pvParameters) {
  (void)pvParameters;
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(CHECK_INTERVAL_MS));
    taskMonitorCheck();
  }
}

void taskMonitorBegin() {
  /* Core 0 with Task1 and WiFiTask; the stack holds an NVS write */
  xTaskCreatePinnedToCore(taskMonitorTaskCode, "Monitor", 4096, nullptr, 1, nullptr, 0);
}

void taskMonitorNoteControlLoop(uint32_t cycleUs) {
  uint32_t cycles = g_controlCycles + 1;
  g_controlCycles = cycles;
  if (cycles > 1 && cycleUs > g_worstCycleUs && cycleUs < CYCLE_IGNORE_US) g_worstCycleUs = cycleUs;
}

void taskMonitorNoteVin(uint16_t vin_mV) {
  if (millis() < VIN_SETTLE_MS) return;
  if (g_minVin_mV == 0 || vin_mV < g_minVin_mV) g_minVin_mV = vin_mV;
}

uint32_t taskMonitorWorstCycleUs() {
  return g_worstCycleUs;
}

uint16_t taskMonitorMinVin_mV() {
  return g_minVin_mV;
}
