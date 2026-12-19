#include "connectivity_portal_internal.h"
#include <esp_app_desc.h>
#include <esp_core_dump.h>
#include <esp_flash.h>
#include "display_recovery.h"
#include "fault_log.h"
#include "task_monitor.h"

/* Fault log and crash dump downloads for support. Read-only. */

static void appendNumber(String& out, const char* key, uint32_t value) {
  char row[48];
  snprintf(row, sizeof(row), ",\n  \"%s\": %lu", key, (unsigned long)value);
  out += row;
}

static void appendText(String& out, const char* key, const char* value) {
  out += ",\n  \"";
  out += key;
  out += "\": \"";
  appendJsonEscaped(out, value);
  out += "\"";
}

static void appendCrash(String& out) {
  FaultLogCrash crash;
  if (!faultLogLastCrash(&crash)) {
    out += ",\n  \"lastCrash\": null";
    return;
  }
  char hex[16];
  out += ",\n  \"lastCrash\": {\"task\": \"";
  appendJsonEscaped(out, crash.task);
  snprintf(hex, sizeof(hex), "0x%08lx", (unsigned long)crash.pc);
  out += "\", \"pc\": \"";
  out += hex;
  /* Tells which build the addresses belong to: compare with elfSha above */
  out += "\", \"elfSha\": \"";
  appendJsonEscaped(out, crash.elfSha);
  out += "\", \"backtrace\": [";
  for (uint8_t i = 0; i < crash.backtraceDepth; i++) {
    snprintf(hex, sizeof(hex), "%s\"0x%08lx\"", i ? ", " : "", (unsigned long)crash.backtrace[i]);
    out += hex;
  }
  out += "]}";
}

void handleFaultLog() {
  char text[32];
  String out;
  out.reserve(1600);
  out += "{\n  \"format\": \"espeed32-fault-log-v1\"";

  getDeviceIdSuffix(text, sizeof(text));
  appendText(out, "deviceId", text);
  snprintf(text, sizeof(text), "%d.%d", SW_MAJOR_VERSION, SW_MINOR_VERSION);
  appendText(out, "firmware", text);
  appendText(out, "build", __DATE__ " " __TIME__);
  esp_app_get_elf_sha256(text, sizeof(text));
  appendText(out, "elfSha", text);
  HAL_GetTriggerSensorInfo(text, sizeof(text));
  appendText(out, "sensor", text);
  appendText(out, "sensorStatus", HAL_TriggerSensorReady() ? "OK" : "FAULT");
  appendText(out, "displayStatus", displayIsOnline() ? "OK" : "LOST");

  /* Counters since the last reset of the log */
  appendNumber(out, "boots", faultLogBoots());
  appendNumber(out, "bootPowerOn", faultLogGet(FAULT_LOG_RST_POWER));
  appendNumber(out, "bootLowVoltage", faultLogGet(FAULT_LOG_RST_BROWNOUT));
  appendNumber(out, "bootCrash", faultLogGet(FAULT_LOG_RST_CRASH));
  appendNumber(out, "bootFroze", faultLogGet(FAULT_LOG_RST_WATCHDOG));
  appendNumber(out, "menuFroze", faultLogGet(FAULT_LOG_STALL_UI));
  appendNumber(out, "motorFroze", faultLogGet(FAULT_LOG_STALL_MOTOR));
  appendNumber(out, "displayLost", faultLogGet(FAULT_LOG_OLED_LOST));
  appendNumber(out, "displayRecovered", faultLogGet(FAULT_LOG_OLED_RECOVERED));
  appendNumber(out, "sensorReadErrors", faultLogGet(FAULT_LOG_HAL_READ));
  appendNumber(out, "sensorFrozen", faultLogGet(FAULT_LOG_HAL_FROZEN));
  appendNumber(out, "sensorRecovered", faultLogGet(FAULT_LOG_HAL_RECOVERED));

  /* This boot only */
  appendText(out, "thisBootCause", HAL_GetResetReasonName(esp_reset_reason()));
  appendNumber(out, "uptimeSeconds", millis() / 1000UL);
  appendNumber(out, "vinMin_mV", taskMonitorMinVin_mV());
  appendNumber(out, "controlCycleMax_us", taskMonitorWorstCycleUs());
  appendNumber(out, "heapFree", ESP.getFreeHeap());
  appendNumber(out, "heapMin", ESP.getMinFreeHeap());
  appendNumber(out, "stackFreeUi", uxTaskGetStackHighWaterMark(Task1));
  appendNumber(out, "stackFreeMotor", uxTaskGetStackHighWaterMark(Task2));
  appendNumber(out, "stackFreeWifi", uxTaskGetStackHighWaterMark(WiFiTask));

  appendCrash(out);
  out += "\n}\n";
  g_wifiServer->send(200, "application/json", out);
}

void handleCoreDump() {
  size_t addr = 0;
  size_t size = 0;
  if (esp_core_dump_image_check() != ESP_OK || esp_core_dump_image_get(&addr, &size) != ESP_OK) {
    g_wifiServer->send(404, "application/json", "{\"ok\":false,\"error\":\"No crash dump stored\"}");
    return;
  }

  static constexpr size_t CHUNK = 1024;
  char* buffer = (char*)malloc(CHUNK);
  if (buffer == nullptr) {
    g_wifiServer->send(503, "application/json", "{\"ok\":false,\"error\":\"Out of memory\"}");
    return;
  }
  g_wifiServer->setContentLength(size);
  g_wifiServer->send(200, "application/octet-stream", "");
  for (size_t offset = 0; offset < size && g_wifiServer->client().connected(); offset += CHUNK) {
    size_t n = min(CHUNK, size - offset);
    if (esp_flash_read(NULL, buffer, addr + offset, n) != ESP_OK) break;  /* Short body: the browser reports a failed download */
    g_wifiServer->sendContent(buffer, n);
  }
  free(buffer);
}
