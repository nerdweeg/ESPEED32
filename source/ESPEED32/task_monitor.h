#ifndef TASK_MONITOR_H_
#define TASK_MONITOR_H_

#include <stdint.h>

/* Watches Task1 (UI) and Task2 (motor) and records a stall in the fault log.
 * It never restarts anything: a user can only cycle the power on a frozen
 * controller, and the stored counter then tells which task had stopped. */

void taskMonitorBegin();                             /* After Task1 and Task2 exist */
void taskMonitorNoteUiLoop();                        /* Call once per Task1 iteration */
void taskMonitorNoteControlLoop(uint32_t cycleUs);   /* Call from Task2, once per control cycle */
void taskMonitorNoteVin(uint16_t vin_mV);            /* Call from Task2 */

uint32_t taskMonitorWorstCycleUs();                  /* Longest control cycle since boot */
uint16_t taskMonitorMinVin_mV();                     /* Lowest input voltage since boot, 0 until known */

#endif  /* TASK_MONITOR_H_ */
