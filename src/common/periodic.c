#define _POSIX_C_SOURCE 200809L

#include "periodic.h"
#include <errno.h>
#include <stddef.h>

static void advance_deadline(PeriodicSchedule *schedule)
{
    schedule->next_deadline.tv_sec +=
        schedule->period_ms / 1000;

    schedule->next_deadline.tv_nsec +=
        (long)(schedule->period_ms % 1000) * 1000000L;

    if (schedule->next_deadline.tv_nsec >= 1000000000L) {
        schedule->next_deadline.tv_sec++;
        schedule->next_deadline.tv_nsec -= 1000000000L;
    }
}

static bool deadline_reached(const struct timespec *deadline,
                             const struct timespec *now)
{
    return deadline->tv_sec < now->tv_sec ||
           (deadline->tv_sec == now->tv_sec &&
            deadline->tv_nsec <= now->tv_nsec);
}

bool periodic_start(PeriodicSchedule *schedule,
                    unsigned int period_ms)
{
    if (schedule == NULL || period_ms == 0) {
        return false;
    }

    if (clock_gettime(CLOCK_MONOTONIC,
                      &schedule->next_deadline) != 0) {
        return false;
    }

    schedule->period_ms = period_ms;
    schedule->skipped_periods = 0;
    advance_deadline(schedule);

    return true;
}

bool periodic_wait_next(PeriodicSchedule *schedule)
{
    if (schedule == NULL || schedule->period_ms == 0) {
        return false;
    }

    int ret;

    do {
        ret = clock_nanosleep(CLOCK_MONOTONIC,
                              TIMER_ABSTIME,
                              &schedule->next_deadline,
                              NULL);
    } while (ret == EINTR);

    if (ret != 0) {
        return false;
    }

    advance_deadline(schedule);

    struct timespec now;

    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) {
        return false;
    }

    /* Skip expired deadlines rather than run catch-up bursts. */
    while (deadline_reached(&schedule->next_deadline, &now)) {
        schedule->skipped_periods++;
        advance_deadline(schedule);
    }

    return true;
}
