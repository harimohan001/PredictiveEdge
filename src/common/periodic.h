#ifndef PERIODIC_H
#define PERIODIC_H

#include <stdbool.h>
#include <time.h>

typedef struct {
    struct timespec next_deadline;
    unsigned int period_ms;
    unsigned long skipped_periods;
} PeriodicSchedule;

/* Set the first deadline to one period from now. */
bool periodic_start(PeriodicSchedule *schedule,
                    unsigned int period_ms);

/* Wait for the next deadline and advance the schedule. */
bool periodic_wait_next(PeriodicSchedule *schedule);

#endif /* PERIODIC_H */
