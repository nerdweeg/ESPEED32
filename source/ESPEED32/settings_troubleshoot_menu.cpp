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

/* Pascal case, upper-cased for the UPPER text style. At most 16 characters. */
static const char* const TROUBLE_LABELS[LANG_COUNT][TROUBLE_LABEL_COUNT] = {
  /* NOR */ {"Omstarter", "Krasj/frys", "Display", "Sensor", "System", "Test"},
  /* ENG */ {"Restarts", "Crash/freeze", "Display", "Sensor", "System", "Test"},
  /* ESP */ {"Reinicios", "Fallo/bloqueo", "Pantalla", "Sensor", "Sistema", "Test"},
  /* DEU */ {"Neustarts", "Absturz", "Display", "Sensor", "System", "Test"},
  /* ITA */ {"Riavvii", "Crash/blocco", "Display", "Sensore", "Sistema", "Test"},
  /* NLD */ {"Herstarts", "Crash/vast", "Display", "Sensor", "Systeem", "Test"},
  /* POR */ {"Reinicios", "Falha/bloqueio", "Ecra", "Sensor", "Sistema", "Teste"},
  /* SWE */ {"Omstarter", "Krasch/frys", "Display", "Sensor", "System", "Test"}
};

enum TroubleText : uint8_t {
  TXT_BOOTS,
  TXT_POWER_ON,
  TXT_LOW_VOLTAGE,
  TXT_CRASHED,
  TXT_FROZE,
  TXT_LAST_CRASH,
  TXT_PART,
  TXT_ADDRESS,
  TXT_MENU_FROZE,
  TXT_MOTOR_FROZE,
  TXT_STATUS,
  TXT_LOST,
  TXT_RECOVERED,
  TXT_TYPE,
  TXT_READ_ERROR,
  TXT_STUCK,
  TXT_TIME_ON,
  TXT_LOWEST_V,
  TXT_MOTOR_DELAY,
  TXT_MEMORY,
  TXT_OK,
  TXT_FAULT,
  TXT_MENU,
  TXT_FAULT_LOG,
  TXT_COUNT
};

/* Row texts, one line per text. Plain words, since users read them without the
 * manual. Keep in step with the Troubleshooting table in docs_src. */
static const char* const TROUBLE_TEXTS[TXT_COUNT][LANG_COUNT] = {
  /*                NOR  ENG  ESP  DEU  ITA  NLD  POR  SWE */
  /* BOOTS       */ {"Oppstarter", "Starts", "Arranques", "Starts", "Avvii", "Starts", "Arranques", "Starter"},
  /* POWER_ON    */ {"Skrudd pa", "Switched on", "Encendido", "Strom an", "Acceso", "Aangezet", "Ligado", "Paslagen"},
  /* LOW_VOLTAGE */ {"Lav spenning", "Low voltage", "Tension baja", "Unterspann.", "Tens. bassa", "Lage spann.", "Tensao baixa", "Lag spanning"},
  /* CRASHED     */ {"Krasjet", "Crashed", "Fallo", "Abgestuerzt", "Crash", "Gecrasht", "Falha", "Kraschat"},
  /* FROZE       */ {"Fros", "Froze", "Bloqueado", "Eingefroren", "Bloccato", "Vastgelopen", "Bloqueado", "Frusit"},
  /* LAST_CRASH  */ {"Siste krasj", "Last crash", "Ultimo fallo", "Letzter Abst.", "Ultimo crash", "Laatste crash", "Ultima falha", "Senaste krasch"},
  /* PART        */ {"Del", "Part", "Parte", "Teil", "Parte", "Deel", "Parte", "Del"},
  /* ADDRESS     */ {"Adresse", "Address", "Direcc.", "Adresse", "Indir.", "Adres", "Ender.", "Adress"},
  /* MENU_FROZE  */ {"Meny fros", "Menu froze", "Menu bloq.", "Menue fror", "Menu blocc.", "Menu vast", "Menu bloq.", "Meny frusit"},
  /* MOTOR_FROZE */ {"Motor fros", "Motor froze", "Motor bloq.", "Motor fror", "Motore bloc.", "Motor vast", "Motor bloq.", "Motor frusit"},
  /* STATUS      */ {"Status", "Status", "Estado", "Status", "Stato", "Status", "Estado", "Status"},
  /* LOST        */ {"Mistet", "Lost", "Perdida", "Verloren", "Perso", "Weggevallen", "Perdido", "Tappad"},
  /* RECOVERED   */ {"Fikset", "Recovered", "Recuperado", "Behoben", "Ripristinato", "Hersteld", "Recuperado", "Lagad"},
  /* TYPE        */ {"Type", "Type", "Tipo", "Typ", "Tipo", "Type", "Tipo", "Typ"},
  /* READ_ERROR  */ {"Lesefeil", "Read errors", "Err. lectura", "Lesefehler", "Err. lettura", "Leesfouten", "Err. leitura", "Lasfel"},
  /* STUCK       */ {"Sto fast", "Stuck", "Atascado", "Haengt fest", "Bloccato", "Bleef hangen", "Preso", "Fastnat"},
  /* TIME_ON     */ {"Tid pa", "Time on", "Tiempo", "Laufz.", "Acceso", "Tijd", "Tempo", "Tid pa"},
  /* LOWEST_V    */ {"Lavest V", "Lowest V", "V minima", "V minimum", "V minima", "V laagste", "V minima", "V lagst"},
  /* MOTOR_DELAY */ {"Motorpause", "Motor wait", "Pausa mot.", "Motorpause", "Pausa mot.", "Motorpauze", "Pausa mot.", "Motorpaus"},
  /* MEMORY      */ {"Min minne", "Lowest mem", "Mem. min.", "Speicher", "Mem. min.", "Geheugen", "Mem. min.", "Min. minne"},
  /* OK          */ {"OK", "OK", "OK", "OK", "OK", "OK", "OK", "OK"},
  /* FAULT       */ {"FEIL", "FAULT", "FALLO", "FEHLER", "GUASTO", "FOUT", "FALHA", "FEL"},
  /* MENU        */ {"Meny", "Menu", "Menu", "Menue", "Menu", "Menu", "Menu", "Meny"},
  /* FAULT_LOG   */ {"Feillogg", "Fault log", "Registro", "Protokoll", "Registro", "Foutlog", "Registo", "Fellogg"},
};

static const char* txt(TroubleText id) {
  return TROUBLE_TEXTS[id][g_storedVar.language];
}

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
 * screen clear and does not flicker. A long value cuts the label, never itself. */
static void drawTextRow(uint8_t row, const char* label, const char* value) {
  char text[ROW_CHARS + 1];
  size_t valueLen = min(strlen(value), (size_t)ROW_CHARS);
  size_t labelLen = copyLabel(text, sizeof(text), label);
  size_t labelRoom = (valueLen < ROW_CHARS) ? ROW_CHARS - valueLen - 1 : 0;
  if (labelLen > labelRoom) labelLen = labelRoom;
  memset(text + labelLen, ' ', ROW_CHARS - labelLen);
  text[ROW_CHARS] = '\0';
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

/* Say what the task does instead of its FreeRTOS name; unknown system tasks keep theirs */
static const char* taskLabel(const char* task) {
  if (strcmp(task, "Task1") == 0) return txt(TXT_MENU);
  if (strcmp(task, "Task2") == 0) return "Motor";
  if (strcmp(task, "WiFiTask") == 0) return "WiFi";
  return task;
}

static void drawPage(uint8_t page, bool hasCrash, const FaultLogCrash& crash) {
  char text[17];
  drawLabel(0, TROUBLE_LABELS[g_storedVar.language][page], true);

  switch (page) {
    case ITEM_RESTARTS:
      drawNumberRow(2, txt(TXT_BOOTS), faultLogBoots());
      drawCounterRow(3, txt(TXT_POWER_ON), FAULT_LOG_RST_POWER);
      drawCounterRow(4, txt(TXT_LOW_VOLTAGE), FAULT_LOG_RST_BROWNOUT);
      drawCounterRow(5, txt(TXT_CRASHED), FAULT_LOG_RST_CRASH);
      drawCounterRow(6, txt(TXT_FROZE), FAULT_LOG_RST_WATCHDOG);
      break;

    case ITEM_CRASH:
      drawCounterRow(2, txt(TXT_MENU_FROZE), FAULT_LOG_STALL_UI);
      drawCounterRow(3, txt(TXT_MOTOR_FROZE), FAULT_LOG_STALL_MOTOR);
      drawLabel(5, txt(TXT_LAST_CRASH), false);
      drawTextRow(6, txt(TXT_PART), hasCrash ? taskLabel(crash.task) : "-");
      if (hasCrash) snprintf(text, sizeof(text), "%08lX", (unsigned long)crash.pc);
      else snprintf(text, sizeof(text), "-");
      drawTextRow(7, txt(TXT_ADDRESS), text);
      break;

    case ITEM_DISPLAY:
      drawTextRow(2, txt(TXT_STATUS), displayIsOnline() ? txt(TXT_OK) : txt(TXT_FAULT));
      drawCounterRow(3, txt(TXT_LOST), FAULT_LOG_OLED_LOST);
      drawCounterRow(4, txt(TXT_RECOVERED), FAULT_LOG_OLED_RECOVERED);
      break;

    case ITEM_SENSOR:
      drawTextRow(2, txt(TXT_STATUS), HAL_TriggerSensorReady() ? txt(TXT_OK) : txt(TXT_FAULT));
      HAL_GetTriggerSensorActiveTypeLabel(text, sizeof(text));
      drawTextRow(3, txt(TXT_TYPE), text);
      drawCounterRow(4, txt(TXT_READ_ERROR), FAULT_LOG_HAL_READ);
      drawCounterRow(5, txt(TXT_STUCK), FAULT_LOG_HAL_FROZEN);
      drawCounterRow(6, txt(TXT_RECOVERED), FAULT_LOG_HAL_RECOVERED);
      break;

    case ITEM_SYSTEM: {
      uint32_t minutes = millis() / 60000UL;
      snprintf(text, sizeof(text), "%luh %02lum", (unsigned long)(minutes / 60), (unsigned long)(minutes % 60));
      drawTextRow(2, txt(TXT_TIME_ON), text);
      uint16_t vin = taskMonitorMinVin_mV();
      snprintf(text, sizeof(text), "%u.%uV", vin / 1000U, (vin % 1000U) / 100U);
      drawTextRow(3, txt(TXT_LOWEST_V), text);
      uint32_t gapUs = taskMonitorWorstCycleUs();
      if (gapUs < 10000UL) {
        snprintf(text, sizeof(text), "%lu.%lums", (unsigned long)(gapUs / 1000), (unsigned long)(gapUs % 1000 / 100));
      } else {
        snprintf(text, sizeof(text), "%lums", (unsigned long)(gapUs / 1000));
      }
      drawTextRow(4, txt(TXT_MOTOR_DELAY), text);
      snprintf(text, sizeof(text), "%lukB", (unsigned long)(ESP.getMinFreeHeap() / 1024));
      drawTextRow(5, txt(TXT_MEMORY), text);
      break;
    }

    default:
      break;
  }
}

static void resetTroubleshootLog() {
  char label[17];
  copyLabel(label, sizeof(label), txt(TXT_FAULT_LOG));
  if (!showResetConfirmDialog(label)) return;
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
