#ifndef ALERT_H
#define ALERT_H

#include <stddef.h>

typedef struct {
    char previous_status[16];
} AlertState;

/* State must initially be zero-initialized.
 * Called by the dedicated alert thread only.
 */
void alert_report(AlertState *state,
                  size_t sample_number,
                  const char *status);

#endif /* ALERT_H */
