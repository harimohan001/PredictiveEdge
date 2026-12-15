#ifndef MOTOR_STOP_H
#define MOTOR_STOP_H
#include <pthread.h>
#include <stdbool.h>
typedef struct {
    pthread_mutex_t mutex;
    bool enabled, latched;
    unsigned timeout_ms;
    int error;
    const char *reason;
} MotorStop;
int motor_stop_init(MotorStop *,bool,unsigned);
/* One latched attempt per session, both pins attempted, no start/rearm API. */
int motor_stop_request(MotorStop *,const char *);
const char *motor_stop_state(MotorStop *);
int motor_stop_destroy(MotorStop *);
/* Production spawn backend, replaced ONLY in host integration tests. */
int motor_command_run(unsigned pin,unsigned timeout_ms);
#endif
