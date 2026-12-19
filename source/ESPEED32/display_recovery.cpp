#include "display_recovery.h"
#include <Arduino.h>
#include <Wire.h>
#include "HAL.h"
#include "app_globals.h"
#include "connectivity_portal.h"
#include "fault_log.h"

/* A full 32-byte write takes about 0.4 ms. A redraw is dozens of writes, so
 * Wire's 50 ms default would stall the UI for seconds on a hung bus. */
static constexpr uint16_t DISPLAY_I2C_TIMEOUT_MS = 10;
static constexpr int32_t DISPLAY_I2C_CLOCK_HZ = 800000L;
static constexpr uint32_t DISPLAY_CHECK_INTERVAL_MS = 1000;
static constexpr uint8_t DISPLAY_FAIL_THRESHOLD = 2;  /* One missed check can be plain I2C noise */

static bool g_displayOnline = false;

static bool displayAnswers() {
  if (g_obd.oled_addr == 0) return false;
  Wire.beginTransmission(g_obd.oled_addr);
  return Wire.endTransmission() == 0;
}

/* Draw into the back buffer only: the UI stays responsive without a display,
 * and the buffer holds the current screen when the display comes back. */
static void displaySetOffline() {
  g_displayOnline = false;
  g_obd.type = LCD_VIRTUAL;
  g_obd.width = g_obd.native_width = OLED_WIDTH;
  g_obd.height = g_obd.native_height = OLED_HEIGHT;
}

static bool displayStart() {
  HAL_FreeI2cBus(SDA1_PIN, SCL1_PIN);
  Wire.setTimeOut(DISPLAY_I2C_TIMEOUT_MS);
  g_obd.oled_addr = 0;  /* Set by the library only when a display answers */
  /* The return value is not usable as a success flag: it is also
   * OLED_NOT_FOUND for a working display with an unknown controller ID. */
  (void)obdI2CInit(&g_obd, MY_OLED, OLED_ADDR, FLIP180, INVERT_DISP, USE_HW_I2C,
                   SDA1_PIN, SCL1_PIN, RESET_PIN, DISPLAY_I2C_CLOCK_HZ);
  g_displayOnline = displayAnswers();
  if (!g_displayOnline) displaySetOffline();
  obdSetBackBuffer(&g_obd, ucBackBuffer);
  return g_displayOnline;
}

void displayBegin() {
  if (displayStart()) {
    Serial.println("[BOOT] OLED ready");
  } else {
    Serial.println("[BOOT] OLED not found; retrying in the background");
    faultLogIncrement(FAULT_LOG_OLED_LOST);
  }
  obdFill(&g_obd, OBD_WHITE, 1);
}

void serviceDisplayHealth() {
  static uint32_t lastCheckMs = 0;
  static uint8_t failedChecks = 0;

  uint32_t now = millis();
  if (now - lastCheckMs < DISPLAY_CHECK_INTERVAL_MS) return;
  lastCheckMs = now;
  if (isOtaInProgress()) return;  /* WiFiTask draws the upload progress */

  if (g_displayOnline) {
    if (displayAnswers()) {
      failedChecks = 0;
      return;
    }
    if (++failedChecks < DISPLAY_FAIL_THRESHOLD) return;
    Serial.println("[OLED] Display stopped answering, re-initialising");
    displaySetOffline();
    faultLogIncrement(FAULT_LOG_OLED_LOST);
  }

  Wire.end();
  if (displayStart()) {
    failedChecks = 0;
    obdDumpBuffer(&g_obd, NULL, 1, 0, 0);
    faultLogIncrement(FAULT_LOG_OLED_RECOVERED);
    Serial.println("[OLED] Display recovered");
  }
}

bool displayIsOnline() {
  return g_displayOnline;
}
