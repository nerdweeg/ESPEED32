#ifndef FAULT_LOG_H_
#define FAULT_LOG_H_

#include <stdint.h>

/* Persistent fault counters and restart causes.
 * The controller has no wall clock, so the boot count since the last reset is
 * the time reference: "3 read faults over 120 boots".
 * Counters are written to NVS only at boot and when a fault is recorded, so
 * they cost no flash wear in normal use. Never call these from Task2. */
enum FaultLogCounter : uint8_t {
  FAULT_LOG_HAL_READ = 0,    /* Trigger sensor stopped answering (or was not found at boot) */
  FAULT_LOG_HAL_FROZEN,      /* Trigger sensor answered but stopped measuring */
  FAULT_LOG_HAL_RECOVERED,   /* Trigger sensor brought back without a restart */
  FAULT_LOG_OLED_LOST,       /* Display stopped answering (or was not found at boot) */
  FAULT_LOG_OLED_RECOVERED,  /* Display brought back without a power cycle */
  FAULT_LOG_RST_POWER,       /* Boots by cause. POWER also covers the EN button */
  FAULT_LOG_RST_BROWNOUT,    /* Supply voltage dropped too low */
  FAULT_LOG_RST_CRASH,       /* Firmware exception */
  FAULT_LOG_RST_WATCHDOG,    /* Firmware hung and a hardware watchdog restarted it */
  FAULT_LOG_STALL_UI,        /* Task1 stopped running (no restart) */
  FAULT_LOG_STALL_MOTOR,     /* Task2 stopped running (no restart) */
  FAULT_LOG_COUNT
};

void faultLogBegin();                          /* Load counters and count this boot */
void faultLogIncrement(FaultLogCounter counter);
uint32_t faultLogGet(FaultLogCounter counter);
uint32_t faultLogBoots();                      /* Boots since the last reset, this one included */
void faultLogReset();                          /* Zero every counter and drop the stored crash; this boot counts as 1 */

/* Last crash, read from the core dump partition. It survives a power cycle. */
struct FaultLogCrash {
  char task[16];
  uint32_t pc;
  char elfSha[17];         /* Start of the ELF SHA-256 of the build that crashed */
  uint32_t backtrace[16];
  uint8_t backtraceDepth;
};
bool faultLogLastCrash(FaultLogCrash* crash);  /* False when no valid core dump is stored. Reads flash: not for redraw loops */

#endif  /* FAULT_LOG_H_ */
