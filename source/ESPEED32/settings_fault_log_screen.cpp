#include "settings_fault_log_screen.h"
#include <Arduino.h>
#include "slot_ESC.h"
#include "ui_text_access.h"
#include "connectivity_portal.h"
#include "HAL.h"
#include "fault_log.h"
#include "settings_reset_menu.h"
#include "app_globals.h"
#include "power_ui.h"
#include "ui_render.h"
#include "menu_input.h"

/* Row labels in Pascal case, upper-cased for the UPPER text style.
 * At most 9 characters, so a 6-digit value fits on the 16-column row. */
enum HalLogRow : uint8_t { HAL_ROW_READ = 0, HAL_ROW_FROZEN, HAL_ROW_RECOVERED, HAL_ROW_BOOTS, HAL_ROW_COUNT };

static const char* const HAL_LOG_LABELS[LANG_COUNT][HAL_ROW_COUNT] = {
  /* NOR */ {"Lesefeil",  "Frosset",   "Fikset",    "Oppstart"},
  /* ENG */ {"Read err",  "Frozen",    "Recovered", "Boots"},
  /* ESP */ {"Err lect",  "Congelado", "Recuper.",  "Arranques"},
  /* DEU */ {"Lesefehl",  "Eingefr.",  "Behoben",   "Starts"},
  /* ITA */ {"Err lett",  "Bloccato",  "Riprist.",  "Avvii"},
  /* NLD */ {"Leesfout",  "Bevroren",  "Hersteld",  "Starts"},
  /* POR */ {"Err leit",  "Congelado", "Recuper.",  "Arranques"},
  /* SWE */ {"Lasfel",    "Frusen",    "Lagad",     "Uppstart"}
};

static constexpr uint8_t SETTINGS_RESET_ITEM = SETTINGS_ITEMS_COUNT - 3;  /* RESET in SETTINGS_MENU_NAMES */

static void formatCaseLabel(const char* source, char* buffer, size_t bufferSize) {
  if (bufferSize == 0) return;
  size_t out = 0;
  for (; source[out] != '\0' && out + 1 < bufferSize; out++) {
    char c = source[out];
    buffer[out] = (g_storedVar.textCase == TEXT_CASE_UPPER && c >= 'a' && c <= 'z') ? (char)(c - 'a' + 'A') : c;
  }
  buffer[out] = '\0';
}

static void drawLabelValueRow(uint8_t row, const char* label, uint32_t value) {
  char text[12];
  formatCaseLabel(label, text, sizeof(text));
  obdWriteString(&g_obd, 0, 0, row * HEIGHT8x8, text, FONT_8x8, OBD_BLACK, 1);
  char valueStr[12];
  snprintf(valueStr, sizeof(valueStr), "%lu", (unsigned long)value);
  uint8_t x = OLED_WIDTH - (uint8_t)(strlen(valueStr) * WIDTH8x8);
  obdWriteString(&g_obd, 0, x, row * HEIGHT8x8, valueStr, FONT_8x8, OBD_BLACK, 1);
}

/* Counters only grow between resets, so their sum changes whenever one does.
 * The low bit carries the sensor state. */
static uint32_t halLogState() {
  uint32_t sum = faultLogBoots();
  for (uint8_t i = 0; i < FAULT_LOG_COUNT; i++) sum += faultLogGet((FaultLogCounter)i);
  return (sum << 1) | (HAL_TriggerSensorReady() ? 1U : 0U);
}

void showHalFaultLogScreen() {
  const uint16_t lang = g_storedVar.language;
  const uint8_t ITEM_RESET = 0;
  const uint8_t ITEM_BACK = 1;
  const uint8_t NUM_ITEMS = 2;
  const uint32_t REFRESH_MS = 500;  /* Counters can change while the screen is open */

  int8_t sel = ITEM_BACK;
  bool needRedraw = true;
  uint32_t lastRefresh = millis();
  uint32_t shownState = 0;

  g_rotaryEncoder.setAcceleration(MENU_ACCELERATION);
  setUiEncoderBoundaries(0, NUM_ITEMS - 1, false);
  resetUiEncoder(sel);

  uint32_t lastInteraction = millis();
  bool screensaverActive = false;
  uint16_t screensaverEncoderPos = (uint16_t)readUiEncoder();
  BrakeButtonEdge brakeBtn;

  while (true) {
    serviceTimedWiFiPortal();

    bool wakeUp = refreshIdleInteractionFromControls(&lastInteraction, &screensaverActive, &screensaverEncoderPos);
    if (wakeUp) {
      obdFill(&g_obd, OBD_WHITE, 1);
      needRedraw = true;
    }

    if (consumeScreensaverWakeInput(wakeUp)) { continue; }

    if (!wakeUp && g_storedVar.screensaverTimeout > 0 &&
        millis() - lastInteraction > (g_storedVar.screensaverTimeout * 1000UL)) {
      if (g_escVar.trigger_norm == 0) {
        if (!screensaverActive) {
          screensaverActive = true;
          screensaverEncoderPos = readUiEncoder();
          showScreensaver();
        }
        if (serviceIdlePowerTransitions(&lastInteraction, &screensaverActive)) {
          obdFill(&g_obd, OBD_WHITE, 1);
          needRedraw = true;
        }
        delay(10);
        continue;
      }
    }

    if (g_rotaryEncoder.encoderChanged()) {
      lastInteraction = millis();
      sel = (int8_t)readUiEncoder();
      needRedraw = true;
    }

    if (g_rotaryEncoder.isEncoderButtonClicked()) {
      lastInteraction = millis();
      if (sel == ITEM_BACK) break;
      if (sel == ITEM_RESET) {
        if (showResetConfirmDialog("HAL LOG")) {
          faultLogReset();
          obdFill(&g_obd, OBD_WHITE, 1);
          const char* doneText = getResetDoneText(lang);
          int tw = strlen(doneText) * WIDTH12x16;
          if (tw > OLED_WIDTH) tw = OLED_WIDTH;
          obdWriteString(&g_obd, 0, (OLED_WIDTH - tw) / 2, 24, (char*)doneText, FONT_12x16, OBD_BLACK, 1);
          delay(1000);
        }
        if (isEscapeToMainRequested()) break;
        lastInteraction = millis();
        g_rotaryEncoder.setAcceleration(MENU_ACCELERATION);
        setUiEncoderBoundaries(0, NUM_ITEMS - 1, false);
        resetUiEncoder(sel);
      }
      needRedraw = true;
      delay(120);
    }

    if (digitalRead(BUTT_PIN) == BUTTON_PRESSED) {
      lastInteraction = millis();
    }
    if (brakeBtn.pressed()) {
      waitForBrakeButtonRelease();
      break;
    }

    /* Redraw only when a counter or the sensor state changed, to avoid flicker */
    if (millis() - lastRefresh >= REFRESH_MS) {
      lastRefresh = millis();
      if (halLogState() != shownState) needRedraw = true;
    }

    if (needRedraw) {
      obdFill(&g_obd, OBD_WHITE, 1);

      shownState = halLogState();

      /* Title row: HAL plus the active sensor, marked with "!" while it is faulted */
      obdWriteString(&g_obd, 0, 0, 0, (char*)"HAL", FONT_8x8, OBD_BLACK, 1);
      char type[12];
      HAL_GetTriggerSensorActiveTypeLabel(type, sizeof(type));
      char sensor[16];
      snprintf(sensor, sizeof(sensor), "%s%s", HAL_TriggerSensorReady() ? "" : "!", type);
      uint8_t sx = OLED_WIDTH - (uint8_t)(strlen(sensor) * WIDTH8x8);
      obdWriteString(&g_obd, 0, sx, 0, sensor, FONT_8x8, OBD_BLACK, 1);

      const char* const* labels = HAL_LOG_LABELS[lang];
      drawLabelValueRow(2, labels[HAL_ROW_READ], faultLogGet(FAULT_LOG_HAL_READ));
      drawLabelValueRow(3, labels[HAL_ROW_FROZEN], faultLogGet(FAULT_LOG_HAL_FROZEN));
      drawLabelValueRow(4, labels[HAL_ROW_RECOVERED], faultLogGet(FAULT_LOG_HAL_RECOVERED));
      drawLabelValueRow(5, labels[HAL_ROW_BOOTS], faultLogBoots());

      obdWriteString(&g_obd, 0, 0, 6 * HEIGHT8x8, (char*)getSettingsMenuName(lang, SETTINGS_RESET_ITEM),
                     FONT_8x8, (sel == ITEM_RESET) ? OBD_WHITE : OBD_BLACK, 1);
      obdWriteString(&g_obd, 0, 0, 7 * HEIGHT8x8, (char*)getBackLabel(lang),
                     FONT_8x8, (sel == ITEM_BACK) ? OBD_WHITE : OBD_BLACK, 1);

      needRedraw = false;
    }

    if (checkRaceModeEscape()) { requestEscapeToMain(); break; }
    vTaskDelay(10);
  }

  obdFill(&g_obd, OBD_WHITE, 1);
}
