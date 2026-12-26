#ifndef IM_CLOCK_SCHEDULE_H
#define IM_CLOCK_SCHEDULE_H

#include "im_clock_alarm.h"

void clock_schedule_load(void);
/* Return whether anything is due, and a slot mask containing only regular triggers. */
bool clock_schedule_poll(const struct tm *now, unsigned int *regular_due);
void clock_schedule_snooze(unsigned int regular_due);

#endif
