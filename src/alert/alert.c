#include "alert.h"
#include <stdio.h>
#include <string.h>

void alert_report(AlertState *state,
                  size_t sample_number,
                  const char *status)
{
    if (state == NULL || status == NULL) {
        return;
    }

    if (strlen(status) >= sizeof(state->previous_status)) {
        fprintf(stderr, "Alert: status text is too long\n");
        return;
    }

    if (strcmp(state->previous_status, status) == 0) {
        return;
    }

    const char *previous =
        state->previous_status[0] == '\0'
        ? "START"
        : state->previous_status;

    if (strcmp(status, "NORMAL") == 0) {
        if (strcmp(previous, "SENSOR_ERROR") == 0) {
            printf("[RECOVERY] Sample %zu: valid readings resumed; "
                   "current status NORMAL.\n",
                   sample_number);
        } else if (strcmp(previous, "START") != 0) {
            printf("[RECOVERY] Sample %zu: %s -> NORMAL; "
                   "readings returned within experimental limits.\n",
                   sample_number, previous);
        }
    } else if (strcmp(status, "SENSOR_ERROR") == 0) {
        printf("[ALERT] Sample %zu: %s -> SENSOR_ERROR; "
               "invalid reading, machine health unknown.\n",
               sample_number, previous);
    } else {
        printf("[ALERT] Sample %zu: %s -> %s; "
               "experimental monitoring condition changed.\n",
               sample_number, previous, status);
    }

    strcpy(state->previous_status, status);
}
