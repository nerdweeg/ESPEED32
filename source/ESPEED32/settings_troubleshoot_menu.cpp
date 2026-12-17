#include "settings_troubleshoot_menu.h"
#include <Arduino.h>
#include "slot_ESC.h"
#include "ui_text_access.h"
#include "connectivity_portal.h"
#include "HAL.h"
#include "fault_log.h"
#include "task_monitor.h"
#include "display_recovery.h"
#include "diagnostics_self_test.h"
#include "settings_reset_menu.h"
#include "app_globals.h"
#include "power_ui.h"
#include "ui_render.h"
#include "menu_input.h"

enum TroubleItem : uint8_t {
  ITEM_RESTARTS = 0,
  ITEM_CRASH,
  ITEM_DISPLAY,
  ITEM_SENSOR,
  ITEM_SYSTEM,
  ITEM_TEST,
  ITEM_RESET,
  ITEM_BACK,
  ITEM_COUNT  /* 8 rows fill the screen */
};
static constexpr uint8_t TROUBLE_LABEL_COUNT = ITEM_RESET;  /* RESET and BACK use the shared texts */
static constexpr uint8_t PAGE_MENU = ITEM_COUNT;            /* Page value while the menu itself is shown */

/* Pascal case, upper-cased for the UPPER text style. At most 16 characters.
 * The rows inside the pages are English in every language, like ABOUT and the
 * self-test, so a photo of the screen can be read by whoever gives support. */
static const char* const TROUBLE_LABELS[LANG_COUNT][TROUBLE_LABEL_COUNT] = {
  /* NOR */ {"Omstarter",  "Krasj",   "Display",  "Sensor",  "System",  "Test"},
  /* ENG */ {"Restarts",   "Crash",   "Display",  "Sensor",  "System",  "Test"},
  /* ESP */ {"Reinicios",  "Fallo",   "Pantalla", "Sensor",  "Sistema", "Test"},
  /* DEU */ {"Neustarts",  "Absturz", "Display",  "Sensor",  "System",  "Test"},
  /* ITA */ {"Riavvii",    "Crash",   "Display",  "Sensore", "Sistema", "Test"},
  /* NLD */ {"Herstarts",  "Crash",   "Display",  "Sensor",  "Systeem", "Test"},
  /* POR */ {"Reinicios",  "Falha",   "Ecra",     "Sensor",  "Sistema", "Teste"},
  /* SWE */ {"Omstarter",  "Krasch",  "Display",  "Sensor",  "System",  "Test"}
};

static constexpr uint8_t SETTINGS_RESET_ITEM = SETTINGS_ITEMS_COUNT - 3;  /* RESET in SETTINGS_MENU_NAMES */

static constexpr uint8_t ROW_CHARS = OLED_WIDTH / WIDTH8x8;  /* 16 */

/* Copy a label in the configured text style; returns its length */
static size_t copyLabel(char* out, size_t outSize, const char* source) {
  size_t n = 0;
  for (; source[n] != '\0' && n + 1 < outSize; n++) {
    char c = source[n];
    out[n] = (g_storedVar.textCase == TEXT_CASE_UPPER && c >= 'a' && c <= 'z') ? (char)(c - 'a' + 'A') : c;
  }
  out[n] = '\0';
  return n;
}

static void drawLabel(uint8_t row, const char* source, bool selected) {
  char text[ROW_CHARS + 1];
  copyLabel(text, sizeof(text), source);
  obdWriteString(&g_obd, 0, 0, row * HEIGHT8x8, text, FONT_8x8, selected ? OBD_WHITE : OBD_BLACK, 1);
}

/* Label left, value right. Always writes the full row, so a refresh needs no
 * screen clear and does not flicker. A too long value loses its end. */
static void drawTextRow(uint8_t row, const char* label, const char* value) {
  char text[ROW_CHARS + 1];
  size_t labelLen = copyLabel(text, sizeof(text), label);
  memset(text + labelLen, ' ', ROW_CHARS - labelLen);
  text[ROW_CHARS] = '\0';
  size_t room = (labelLen < ROW_CHARS) ? ROW_CHARS - labelLen - 1 : 0;
  size_t valueLen = strlen(value);
  if (valueLen > room) valueLen = room;
  memcpy(text + ROW_CHARS - valueLen, value, valueLen);
  obdWriteString(&g_obd, 0, 0, row * HEIGHT8x8, text, FONT_8x8, OBD_BLACK, 1);
}

static void drawNumberRow(uint8_t row, const char* label, uint32_t value) {
  char text[12];
  snprintf(text, sizeof(text), "%lu", (unsigned long)value);
  drawTextRow(row, label, text);
}

static void drawCounterRow(uint8_t row, const char* label, FaultLogCounter counter) {
  drawNumberRow(row, label, faultLogGet(counter));
}

static void drawMenu(uint8_t sel) {
  const uint8_t lang = g_storedVar.language;
  for (uint8_t i = 0; i < ITEM_COUNT; i++) {
    const char* label = (i == ITEM_BACK)  ? getBackLabel(lang)
                      : (i == ITEM_RESET) ? getSettingsMenuName(lang, SETTINGS_RESET_ITEM)
                                          : TROUBLE_LABELS[lang][i];
    drawLabel(i, label, i == sel);
  }
}

static void drawPage(uint8_t page, bool hasCrash, const FaultLogCrash& crash) {
  char text[17];
  drawLabel(0, TROUBLE_LABELS[g_storedVar.language][page], true);

  switch (page) {
    case ITEM_RESTARTS:
      drawNumberRow(2, "Boots", faultLogBoots());
      drawCounterRow(3, "Power on", FAULT_LOG_RST_POWER);
      drawCounterRow(4, "Brownout", FAULT_LOG_RST_BROWNOUT);
      drawCounterRow(5, "Crash", FAULT_LOG_RST_CRASH);
      drawCounterRow(6, "Watchdog", FAULT_LOG_RST_WATCHDOG);
      break;

    case ITEM_CRASH:
      drawTextRow(2, "Task", hasCrash ? crash.task : "-");
      if (hasCrash) snprintf(text, sizeof(text), "%08lX", (unsigned long)crash.pc);
      else snprintf(text, sizeof(text), "-");
      drawTextRow(3, "Addr", text);
      drawCounterRow(5, "UI hung", FAULT_LOG_STALL_UI);
      drawCounterRow(6, "Motor hung", FAULT_LOG_STALL_MOTOR);
      break;

    case ITEM_DISPLAY:
      drawTextRow(2, "Status", displayIsOnline() ? "OK" : "LOST");
      drawCounterRow(3, "Lost", FAULT_LOG_OLED_LOST);
      drawCounterRow(4, "Recovered", FAULT_LOG_OLED_RECOVERED);
      break;

    case ITEM_SENSOR:
      HAL_GetTriggerSensorActiveTypeLabel(text, sizeof(text));
      drawTextRow(2, "Type", text);
      drawTextRow(3, "Status", HAL_TriggerSensorReady() ? "OK" : "FAULT");
      drawCounterRow(4, "Read err", FAULT_LOG_HAL_READ);
      drawCounterRow(5, "Frozen", FAULT_LOG_HAL_FROZEN);
      drawCounterRow(6, "Recovered", FAULT_LOG_HAL_RECOVERED);
      break;

    case ITEM_SYSTEM: {
      uint32_t minutes = millis() / 60000UL;
      snprintf(text, sizeof(text), "%luh %02lum", (unsigned long)(minutes / 60), (unsigned long)(minutes % 60));
      drawTextRow(1, "Uptime", text);
      uint16_t vin = taskMonitorMinVin_mV();
      snprintf(text, sizeof(text), "%u.%uV", vin / 1000U, (vin % 1000U) / 100U);
      drawTextRow(2, "Vin min", text);
      snprintf(text, sizeof(text), "%luus", (unsigned long)taskMonitorWorstCycleUs());
      drawTextRow(3, "Loop max", text);
      drawNumberRow(4, "Heap min", ESP.getMinFreeHeap());
      drawNumberRow(5, "Stk UI", uxTaskGetStackHighWaterMark(Task1));
      drawNumberRow(6, "Stk motor", uxTaskGetStackHighWaterMark(Task2));
      drawNumberRow(7, "Stk WiFi", uxTaskGetStackHighWaterMark(WiFiTask));
      break;
    }

    default:
      break;
  }
}

static void resetTroubleshootLog() {
  if (!showResetConfirmDialog("FAULT LOG")) return;
  faultLogReset();
  obdFill(&g_obd, OBD_WHITE, 1);
  const char* doneText = getResetDoneText(g_storedVar.language);
  int tw = strlen(doneText) * WIDTH12x16;
  if (tw > OLED_WIDTH) tw = OLED_WIDTH;
  obdWriteString(&g_obd, 0, (OLED_WIDTH - tw) / 2, 24, (char*)doneText, FONT_12x16, OBD_BLACK, 1);
  delay(1000);
}

void showTroubleshootMenu() {
  const uint32_t REFRESH_MS = 1000;  /* Values can change while a page is open */

  uint8_t sel = 0;
  uint8_t page = PAGE_MENU;
  FaultLogCrash crash = {};
  bool hasCrash = false;
  bool clearScreen = true;
  bool needRedraw = true;
  uint32_t lastRefresh = millis();
  uint32_t lastInteraction = millis();
  bool screensaverActive = false;

  auto setupEncoder = [&]() {
    g_rotaryEncoder.setAcceleration(MENU_ACCELERATION);
    setUiEncoderBoundaries(0, ITEM_COUNT - 1, false);
    resetUiEncoder(sel);
  };
  auto showMenu = [&]() {
    page = PAGE_MENU;
    setupEncoder();
    clearScreen = true;
  };

  setupEncoder();
  uint16_t screensaverEncoderPos = (uint16_t)readUiEncoder();
  BrakeButtonEdge brakeBtn;

  while (true) {
    serviceTimedWiFiPortal();

    bool wakeUp = refreshIdleInteractionFromControls(&lastInteraction, &screensaverActive, &screensaverEncoderPos);
    if (wakeUp) clearScreen = true;
    if (consumeScreensaverWakeInput(wakeUp)) { continue; }

    if (!wakeUp && g_storedVar.screensaverTimeout > 0 &&
        millis() - lastInteraction > (g_storedVar.screensaverTimeout * 1000UL)) {
      if (g_escVar.trigger_norm == 0) {
        if (!screensaverActive) {
          screensaverActive = true;
          screensaverEncoderPos = readUiEncoder();
          showScreensaver();
        }
        if (serviceIdlePowerTransitions(&lastInteraction, &screensaverActive)) clearScreen = true;
        delay(10);
        continue;
      }
    }

    if (g_rotaryEncoder.encoderChanged()) {
      lastInteraction = millis();
      if (page == PAGE_MENU) {
        sel = (uint8_t)readUiEncoder();
        needRedraw = true;
      }
    }

    if (g_rotaryEncoder.isEncoderButtonClicked()) {
      lastInteraction = millis();
      if (page != PAGE_MENU) {
        showMenu();
      } else if (sel == ITEM_BACK) {
        break;
      } else if (sel == ITEM_TEST || sel == ITEM_RESET) {
        if (sel == ITEM_TEST) showSelfTest();
        else resetTroubleshootLog();
        if (isEscapeToMainRequested()) break;
        lastInteraction = millis();
        showMenu();
      } else {
        page = sel;
        if (page == ITEM_CRASH) hasCrash = faultLogLastCrash(&crash);
        clearScreen = true;
      }
      delay(120);
    }

    if (brakeBtn.pressed()) {
      lastInteraction = millis();
      waitForBrakeButtonRelease();
      if (page == PAGE_MENU) break;
      showMenu();
    }

    /* The crash page is read from flash once, when it is opened */
    if (page != PAGE_MENU && page != ITEM_CRASH && millis() - lastRefresh >= REFRESH_MS) {
      needRedraw = true;
    }

    if (clearScreen) {
      obdFill(&g_obd, OBD_WHITE, 1);
      clearScreen = false;
      needRedraw = true;
    }
    if (needRedraw) {
      needRedraw = false;
      lastRefresh = millis();
      if (page == PAGE_MENU) drawMenu(sel);
      else drawPage(page, hasCrash, crash);
    }

    if (checkRaceModeEscape()) { requestEscapeToMain(); break; }
    vTaskDelay(10);
  }

  obdFill(&g_obd, OBD_WHITE, 1);
}
