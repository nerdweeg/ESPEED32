#ifndef DISPLAY_RECOVERY_H_
#define DISPLAY_RECOVERY_H_

/* OLED start and runtime recovery. The display library ignores I2C errors and
 * the OLED has no reset pin, so a display that stopped answering used to keep
 * its last picture until the next power cycle. Call both from Task1 only. */

void displayBegin();           /* Start the bus and the OLED; keeps retrying later if it is not found */
void serviceDisplayHealth();   /* Cheap enough for every UI loop: checks the OLED once a second */
bool displayIsOnline();

#endif  /* DISPLAY_RECOVERY_H_ */
