#ifndef FAULT_LOG_H_
#define FAULT_LOG_H_

#include <stdint.h>

/* Persistent fault counters, shown under SETTINGS -> HARDWARE -> HAL LOG.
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
  FAULT_LOG_COUNT
};

void faultLogBegin();                          /* Load counters and count this boot */
void faultLogIncrement(FaultLogCounter counter);
uint32_t faultLogGet(FaultLogCounter counter);
uint32_t faultLogBoots();                      /* Boots since the last reset, this one included */
void faultLogReset();                          /* Zero every counter; this boot counts as 1 */

#endif  /* FAULT_LOG_H_ */
