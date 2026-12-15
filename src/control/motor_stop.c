#include "motor_stop.h"
#include <stdio.h>
#include <string.h>
int motor_stop_init(MotorStop *m,bool enabled,unsigned timeout) {
    memset(m,0,sizeof(*m));m->enabled=enabled;m->timeout_ms=timeout;
    return pthread_mutex_init(&m->mutex,NULL);
}
int motor_stop_request(MotorStop *m,const char *reason) {
    int e=pthread_mutex_lock(&m->mutex);if(e) return e;
    if(!m->latched) {
        m->latched=true;m->reason=reason;
        if(m->enabled) {
            int a=motor_command_run(27,m->timeout_ms);
            int b=motor_command_run(22,m->timeout_ms);
            m->error=a?a:b;
            fprintf(stderr,"[STOP] reason=%s GPIO27_result=%d GPIO22_result=%d; %s; "
                    "physical stop NOT verified; restart latched off\n",reason,a,b,
                    m->error?"STOP COMMAND FAILED":"stop command issued");
        } else {
            fprintf(stderr,"[STOP RECOMMENDED] reason=%s; GPIO actions DISABLED; "
                    "operator must remove motor power\n",reason);
        }
    }
    e=m->error;int u=pthread_mutex_unlock(&m->mutex);return e?e:u;
}
const char *motor_stop_state(MotorStop *m) {
    if(pthread_mutex_lock(&m->mutex)) return "CONTROL_ERROR";
    const char *s=!m->latched?(m->enabled?"ARMED_NO_START":"DISABLED"):
        !m->enabled?"DISABLED_STOP_RECOMMENDED":m->error?"STOP_COMMAND_FAILED":"STOP_COMMAND_ISSUED_LATCHED";
    (void)pthread_mutex_unlock(&m->mutex);return s;
}
int motor_stop_destroy(MotorStop *m) {return pthread_mutex_destroy(&m->mutex);}
