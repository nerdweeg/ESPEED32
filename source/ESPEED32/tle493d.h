#ifndef TLE493D_H_
#define TLE493D_H_

/*********************************************************************************************************************/
/*                                                   Includes                                                        */
/*********************************************************************************************************************/
#include "HAL.h"

#ifdef TLE493D_MAG

#include <Wire.h>

/* Datasheet tAPC is in the sub-millisecond range; keep a small margin plus retries. */
static constexpr uint16_t TLE493D_I2C_STABILIZE_MS = 2;

/* I2C fast mode. A 7-byte frame takes about 0.2 ms here, against about 0.7 ms at 100 kHz,
 * which no longer fit inside one 500 us control period. */
static constexpr uint32_t TLE493D_I2C_CLOCK_HZ = 400000UL;
/* Upper bound on a stalled I2C transfer. Task2 blocks for this long on a failed read, so keep
 * it far below Wire's 50 ms default; a good transfer finishes well inside it. */
static constexpr uint16_t TLE493D_I2C_TIMEOUT_MS = 3;

enum class TLE493DVariant : uint8_t {
  NONE = 0,
  W2B6,
  W2B6_A0,
  P3B6
};

extern volatile TLE493DVariant g_tleVariant;
extern uint8_t g_tleAddress;
extern uint8_t g_tleOverrideMode;
extern int16_t g_tleLastAngle;
extern bool g_tleLastAngleValid;

bool TLE493D_ReadFrame(uint8_t address, uint8_t* data, uint8_t bytes);
int16_t TLE493D_ComputeAngle10(int16_t x, int16_t y);
uint8_t TLE493D_NormalizeOverrideMode(uint16_t mode);
uint8_t TLE493D_LoadOverrideMode();
void TLE493D_SaveOverrideMode(uint16_t mode);
void TLE493D_ClearStoredConfig(bool clearMode);
bool TLE493D_ApplyMode(uint8_t overrideMode);

/* Starts the I2C bus, detects the sensor and starts the recovery task.
 * Call once from HAL init, before Task2 runs. */
void TLE493D_Begin();

/* Fault tracking: call TLE493D_NoteReadOutcome() after every TLE493D_ReadFrame()
 * attempt. A single failed read is expected occasionally and not a fault; only a
 * long run of consecutive failures (i.e. the sensor has actually stopped
 * responding, not just missed one frame) is reported as a sustained fault.
 * A sustained fault wakes the recovery task, which frees the I2C bus and
 * re-initialises the sensor. Reads must be skipped until the fault clears:
 * the recovery task owns Wire1 while it is set. */
void TLE493D_NoteReadOutcome(bool success);
bool TLE493D_HasSustainedFault();
/* W2B6 only: pass the diagnosis byte (frame[6]) of every good read. A frame
 * counter that stops changing is reported as a sustained fault. */
void TLE493D_NoteFrameCounter(uint8_t diag);

#endif  /* TLE493D_MAG */

#endif  /* TLE493D_H_ */
