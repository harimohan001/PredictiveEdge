#include "pipeline.h"
#include "../common/periodic.h"
#include "../common/timestamp.h"
#include "../alert/alert.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
static Event error_event(Pipeline *p,size_t number,const char *reason,Health state) {
    double now=p->start_s;(void)timestamp_monotonic_seconds(&now);
    Event e={.number=number,.reason=reason,.decision_elapsed_s=now-p->start_s,
        .sample_age_ms=NAN,.sample={.elapsed_s=NAN,.temperature_c=NAN,.vibration_rms_g=NAN,.monotonic_s=NAN},
        .assessment={.health=state,.reason=reason,.vibration_slope_per_min=NAN,.temperature_slope_per_min=NAN}};
    return e;
}
void pipeline_fail(Pipeline *p,const char *reason) {
    atomic_store(&p->failed,1);atomic_store(&p->abort,true);
    (void)motor_stop_request(&p->motor,reason);
    (void)sample_queue_close(&p->samples);
}
void *prediction_task(void *arg) {
    Pipeline *p=arg;Config *c=&p->config;HealthModel model;health_reset(&model);
    PeriodicSchedule schedule={0};size_t number=0;double last_fresh=p->start_s;
    if(!periodic_start(&schedule,c->prediction_ms)) {
        pipeline_fail(p,"prediction_timer_initialization_failed");
        Event e=error_event(p,number,"prediction_timer_initialization_failed",HEALTH_MONITOR_ERROR);
        (void)event_queue_push(&p->decisions,&e);goto finish;
    }
    for(;;) {
        if(*p->signal_number || atomic_load(&p->abort)) {
            const char *r=*p->signal_number?"interrupted":"monitor_aborted";
            pipeline_fail(p,r);Event e=error_event(p,number,r,HEALTH_MONITOR_ERROR);
            (void)event_queue_push(&p->decisions,&e);break;
        }
        bool done=false;
        for(;;) {
            SensorSample s;SampleQueueResult r=sample_queue_try_pop(&p->samples,&s);
            if(r==SAMPLE_QUEUE_EMPTY)break;
            if(r==SAMPLE_QUEUE_CLOSED) {done=true;break;}
            if(r!=SAMPLE_QUEUE_OK) {
                pipeline_fail(p,"sample_queue_failure");
                Event e=error_event(p,number,"sample_queue_failure",HEALTH_MONITOR_ERROR);
                (void)event_queue_push(&p->decisions,&e);done=true;break;
            }
            double now;
            if(!timestamp_monotonic_seconds(&now)) {
                pipeline_fail(p,"prediction_clock_failure");done=true;break;
            }
            ++number;
            double age=now-s.monotonic_s;
            if(!isfinite(age) || s.monotonic_s<=0 || age<0 || age*1000>c->stale_ms) {
                pipeline_fail(p,"stale_or_invalid_timestamp");
                Event e=error_event(p,number,"stale_or_invalid_timestamp",HEALTH_MONITOR_ERROR);
                (void)event_queue_push(&p->decisions,&e);done=true;break;
            }
            last_fresh=s.monotonic_s;
            Assessment a=health_update(&model,c,&s);
            Event e={.is_sample=true,.number=number,.sample=s,.assessment=a,.reason=a.reason,
                     .decision_elapsed_s=now-p->start_s,.sample_age_ms=age*1000};
            if(event_queue_push(&p->decisions,&e)) {pipeline_fail(p,"decision_queue_closed");done=true;break;}
            if(!a.valid && c->hardware) {
                pipeline_fail(p,"invalid_hardware_sample");done=true;break;
            }
        }
        if(done) {
            if(atomic_load(&p->sensor_result)!=EXIT_SUCCESS && !atomic_load(&p->failed)) {
                pipeline_fail(p,"sensor_acquisition_or_cleanup_failed");
                Event e=error_event(p,number,"sensor_acquisition_or_cleanup_failed",HEALTH_SENSOR_ERROR);
                (void)event_queue_push(&p->decisions,&e);
            }
            break;
        }
        double now;
        if(!timestamp_monotonic_seconds(&now) || (now-last_fresh)*1000>c->stale_ms) {
            pipeline_fail(p,"fresh_data_deadline_missed");
            Event e=error_event(p,number,"fresh_data_deadline_missed",HEALTH_MONITOR_ERROR);
            (void)event_queue_push(&p->decisions,&e);break;
        }
        unsigned long skipped=schedule.skipped_periods;
        if(!periodic_wait_next(&schedule) || schedule.skipped_periods!=skipped) {
            pipeline_fail(p,"prediction_period_missed_or_timer_failed");
            Event e=error_event(p,number,"prediction_period_missed_or_timer_failed",HEALTH_MONITOR_ERROR);
            (void)event_queue_push(&p->decisions,&e);break;
        }
    }
finish:
    if(event_queue_close(&p->decisions))pipeline_fail(p,"decision_queue_close_failed");
    return NULL;
}
void *alert_task(void *arg) {
    Pipeline *p=arg;AlertState transitions={0};Event e;int result;bool previous_v=false, previous_t=false;
    while((result=event_queue_pop(&p->decisions,&e))==0) {
        Health h=e.assessment.health;
        if(h==HEALTH_CRITICAL || h==HEALTH_SENSOR_ERROR || h==HEALTH_MONITOR_ERROR) {
            if(motor_stop_request(&p->motor,e.reason))pipeline_fail(p,"motor_stop_command_failed");
        }
        e.motor_state=motor_stop_state(&p->motor);
        alert_report(&transitions,e.number,health_name(h));
        bool v=h==HEALTH_WARNING && e.assessment.vibration_trend;
        bool t=h==HEALTH_WARNING && e.assessment.temperature_trend;
        if(v && !previous_v) printf("[PREDICTIVE ALERT] Sample %zu: VIBRATION rising; RMS=%.6f g, slope=%.6f g/min (experimental).\n",e.number,e.sample.vibration_rms_g,e.assessment.vibration_slope_per_min);
        if(t && !previous_t) printf("[PREDICTIVE ALERT] Sample %zu: TEMPERATURE rising; reading=%.4f C, slope=%.6f C/min (experimental).\n",e.number,e.sample.temperature_c,e.assessment.temperature_slope_per_min);
        previous_v=v;previous_t=t;
        if(event_queue_push(&p->logs,&e)) {pipeline_fail(p,"log_queue_closed");(void)event_queue_close(&p->decisions);break;}
    }
    if(result<0){pipeline_fail(p,"alert_queue_failure");(void)event_queue_close(&p->decisions);}
    if(event_queue_close(&p->logs))pipeline_fail(p,"log_queue_close_failed");
    return NULL;
}
