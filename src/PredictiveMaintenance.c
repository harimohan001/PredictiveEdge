#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <math.h>
#include <unistd.h>
#include <fcntl.h>
#include <signal.h>
#include <locale.h>
#include "runtime/pipeline.h"
#include "runtime/thread_setup.h"
#include "sensor/sensor_task.h"
#include "sensor/sensor_sim.h"
#include "common/timestamp.h"
#include "logging/capture_log.h"
#include "processing/feature_extraction.h"
static volatile sig_atomic_t interrupted;
static void signal_handler(int n) {interrupted=n;}
static void close_all(Pipeline *p) {
    (void)sample_queue_close(&p->samples);(void)event_queue_close(&p->decisions);(void)event_queue_close(&p->logs);
}
static void print_event(const Config *c,const Event *e) {
    if(e->is_sample) {
        printf("%s %zu | Time: %.3f s | Temperature: ",c->hardware?"Window":"Synthetic sample",e->number,e->sample.elapsed_s);
        if(c->temperature)printf("%.4f C",e->sample.temperature_c);else printf("unavailable");
        printf(" | Combined RMS: %.6f g | Status: %s | Trend: %s | Stop: %s\n",
               e->sample.vibration_rms_g,health_name(e->assessment.health),
               !e->assessment.trend_ready?"WARMUP":e->assessment.upward_trend?"UPWARD_EXPERIMENTAL":"NO_CONFIRMED_UPWARD_TREND",
               e->motor_state);
    } else printf("[MONITOR EVENT] %s | Status: %s | Stop: %s\n",e->reason,health_name(e->assessment.health),e->motor_state);
    fflush(stdout);
}
int main(int argc,char **argv) {
    (void)signal(SIGPIPE,SIG_IGN);
    (void)setlocale(LC_NUMERIC,"C");
    Config c;config_defaults(&c);int parsed=config_parse(&c,argc,argv);
    if(parsed){config_usage(argv[0]);return parsed>0?EXIT_SUCCESS:EXIT_FAILURE;}
    puts("PredictiveMaintenance | R6 | proactive trend monitoring");
    puts(c.hardware?"EXPERIMENTAL HARDWARE MONITORING: real data; limits are NOT validated fault limits.":
                    "SYNTHETIC SIMULATION: hardware is NOT read; GPIO actions prohibited.");
    printf("Mode=%s | windows=%zu | IMU=%s | temperature=%s\n",c.hardware?"hardware":"simulation",
           c.hardware?c.windows:sensor_sim_count(c.scenario),c.i2c_device,c.temperature?"enabled":"unavailable");
    if(!c.hardware) printf("Simulation scenario: %s\n",c.scenario);
    printf("Limits inclusive: WARNING >= %.6f g or %.3f C; CRITICAL >= %.6f g or %.3f C\n",
           c.warn_vibration,c.warn_temperature,c.critical_vibration,c.critical_temperature);
    printf("Warning confirm=%u; clear confirm=%u; trend window=%u; trend confirm=%u\n",
           c.warning_confirm,c.clear_confirm,c.trend_window,c.trend_confirm);
    printf("Experimental rise limits: %.6f g/min, %.3f C/min. No failure-time prediction.\n",
           c.vibration_rise_per_min,c.temperature_rise_per_min);
    printf("Prediction period=%u ms; fresh-data/startup deadline=%u ms\n",c.prediction_ms,c.stale_ms);
    puts("Hardware: 200-frame IMU windows, nominal 100 Hz / 20 Hz bench profile; identity 0x70 model unverified.");
    puts("IMU then temperature: sequential, not continuous gap-free acquisition.");
    puts("Configure verified I2C driver separately: 25 kHz, unit 1 in the tested arrangement.");
    printf("Motor-stop GPIO27/22=%s; no auto-start, no rearm, no physical-stop feedback.\n",c.enable_stop?"ENABLED EXPLICITLY":"DISABLED");
    puts("This is a hackathon prototype, not a certified protective interlock. SIGKILL/power loss cannot be handled in software.");
    fflush(stdout);
    double self=0;const double test[]={.9,1.1,.9,1.1};
    if(!feature_vibration_rms_g(test,4,&self) || fabs(self-.1)>1e-12)return EXIT_FAILURE;
    int lock=open(c.lock_file,O_WRONLY|O_CREAT|O_EXCL,0600);
    if(lock<0){fprintf(stderr,"Single-instance lock unavailable: %s: %s. Do not remove it while another instance runs.\n",c.lock_file,strerror(errno));return EXIT_FAILURE;}
    char pid[32];int n=snprintf(pid,sizeof(pid),"%ld\n",(long)getpid());
    if(write(lock,pid,(size_t)n)!=n){fprintf(stderr,"Could not record lock owner\n");close(lock);unlink(c.lock_file);return EXIT_FAILURE;}
    close(lock);
    Pipeline p={.config=c,.signal_number=&interrupted};
    atomic_init(&p.abort,false);atomic_init(&p.failed,0);atomic_init(&p.sensor_result,EXIT_FAILURE);
    if(motor_stop_init(&p.motor,c.enable_stop,c.gpio_timeout_ms)){unlink(c.lock_file);return EXIT_FAILURE;}
    struct sigaction sa;memset(&sa,0,sizeof(sa));sa.sa_handler=signal_handler;sigemptyset(&sa.sa_mask);
    struct sigaction ignore;memset(&ignore,0,sizeof(ignore));ignore.sa_handler=SIG_IGN;sigemptyset(&ignore.sa_mask);
    if(sigaction(SIGINT,&sa,NULL) || sigaction(SIGTERM,&sa,NULL) || sigaction(SIGHUP,&sa,NULL) || sigaction(SIGPIPE,&ignore,NULL)) {
        (void)motor_stop_request(&p.motor,"signal_handler_install_failed");motor_stop_destroy(&p.motor);unlink(c.lock_file);return EXIT_FAILURE;
    }
    if(!timestamp_monotonic_seconds(&p.start_s)) {
        (void)motor_stop_request(&p.motor,"startup_clock_failed");motor_stop_destroy(&p.motor);unlink(c.lock_file);return EXIT_FAILURE;
    }
    if(!sample_queue_init(&p.samples)) {
        (void)motor_stop_request(&p.motor,"sample_queue_init_failed");motor_stop_destroy(&p.motor);unlink(c.lock_file);return EXIT_FAILURE;
    }
    if(event_queue_init(&p.decisions)) {
        (void)motor_stop_request(&p.motor,"decision_queue_init_failed");sample_queue_destroy(&p.samples);motor_stop_destroy(&p.motor);unlink(c.lock_file);return EXIT_FAILURE;
    }
    if(event_queue_init(&p.logs)) {
        (void)motor_stop_request(&p.motor,"log_queue_init_failed");event_queue_destroy(&p.decisions);sample_queue_destroy(&p.samples);motor_stop_destroy(&p.motor);unlink(c.lock_file);return EXIT_FAILURE;
    }
    CaptureLog log;int e=capture_open(&log,&c);
    if(e) {
        fprintf(stderr,"CSV initialization failed: %s; choose NEW output filename/directory\n",strerror(e));
        (void)motor_stop_request(&p.motor,"log_initialization_failed");close_all(&p);
        event_queue_destroy(&p.logs);event_queue_destroy(&p.decisions);sample_queue_destroy(&p.samples);motor_stop_destroy(&p.motor);unlink(c.lock_file);return EXIT_FAILURE;
    }
    printf("Requested final CSV: %s\nStaging/failed CSV: %s\n",log.final,log.partial);fflush(stdout);
    SensorTaskContext sensor={.queue=&p.samples,.mode=c.hardware?SENSOR_MODE_HARDWARE:SENSOR_MODE_SIMULATION,
        .hardware_windows=c.windows,.temperature_enabled=c.temperature,.result=EXIT_FAILURE,
        .abort_flag=&p.abort,.shared_result=&p.sensor_result,.i2c_device=c.i2c_device,.simulation_period_ms=c.simulation_ms,.scenario=c.scenario};
    pthread_t sensor_thread,prediction_thread,alert_thread;
    bool have_sensor=false,have_prediction=false,have_alert=false;
    bool rt=!c.no_rt && (c.hardware || c.require_rt);
    e=monitored_thread_create(&alert_thread,alert_task,&p,"alert",21,rt,c.require_rt);
    if(!e){have_alert=true;e=monitored_thread_create(&prediction_thread,prediction_task,&p,"prediction",20,rt,c.require_rt);}
    if(!e){have_prediction=true;e=monitored_thread_create(&sensor_thread,sensor_task_run,&sensor,"sensor",10,rt,c.require_rt);}
    if(!e)have_sensor=true;
    if(e) {
        fprintf(stderr,"Worker startup failed: %s\n",strerror(e));pipeline_fail(&p,"worker_startup_failed");
        if(!have_prediction)(void)event_queue_close(&p.decisions);
        if(!have_alert)(void)event_queue_close(&p.logs);
    }
    size_t samples=0;Health last=HEALTH_NORMAL;Event ev;int received;
    while((received=event_queue_pop(&p.logs,&ev))==0) {
        if(ev.is_sample)samples++;
        last=ev.assessment.health;print_event(&c,&ev);
        if(capture_write(&log,&c,&ev) || ferror(stdout)) {
            fprintf(stderr,"Output/log write failed\n");pipeline_fail(&p,"output_or_csv_write_failed");close_all(&p);break;
        }
    }
    if(received<0)pipeline_fail(&p,"log_queue_read_failed");
    if(have_sensor && pthread_join(sensor_thread,NULL)) {pipeline_fail(&p,"sensor_join_failed");close_all(&p);}
    if(have_prediction && pthread_join(prediction_thread,NULL)) {pipeline_fail(&p,"prediction_join_failed");close_all(&p);}
    if(have_alert && pthread_join(alert_thread,NULL))pipeline_fail(&p,"alert_join_failed");
    size_t expected=c.hardware?c.windows:sensor_sim_count(c.scenario);
    if(!have_sensor || sensor.result!=EXIT_SUCCESS || samples!=expected) {
        fprintf(stderr,"Acquisition incomplete: expected %zu sample records; received %zu\n",expected,samples);
        pipeline_fail(&p,"acquisition_incomplete");
    }
    if(interrupted)pipeline_fail(&p,"interrupted");
    /* Even a normal exit requests STOP when explicit motor control is enabled.
     * A prior latched stop is not re-issued or re-armed. */
    if(c.enable_stop && motor_stop_request(&p.motor,"normal_session_end"))atomic_store(&p.failed,1);
    if(!sample_queue_destroy(&p.samples) || event_queue_destroy(&p.decisions) || event_queue_destroy(&p.logs)) {
        atomic_store(&p.failed,1);(void)motor_stop_request(&p.motor,"queue_cleanup_failed");
    }
    double end=p.start_s;
    if(!timestamp_monotonic_seconds(&end)){atomic_store(&p.failed,1);(void)motor_stop_request(&p.motor,"end_clock_failed");}
    Event end_event={.number=samples,.reason=atomic_load(&p.failed)?"session_failed":"session_complete",
        .decision_elapsed_s=end-p.start_s,.sample_age_ms=NAN,
        .sample={.elapsed_s=NAN,.temperature_c=NAN,.vibration_rms_g=NAN},
        .assessment={.health=last,.vibration_slope_per_min=NAN,.temperature_slope_per_min=NAN},
        .motor_state=motor_stop_state(&p.motor)};
    if(capture_write(&log,&c,&end_event)) {atomic_store(&p.failed,1);(void)motor_stop_request(&p.motor,"final_log_write_failed");}
    bool ok=!atomic_load(&p.failed);
    e=capture_finish(&log,ok);
    if(e){fprintf(stderr,"CSV close/publication failed: %s\n",strerror(e));ok=false;(void)motor_stop_request(&p.motor,"csv_publication_failed");}
    printf("Session end: samples=%zu status=%s stop=%s\n",samples,ok?"COMPLETE":"FAILED",motor_stop_state(&p.motor));
    motor_stop_destroy(&p.motor);
    if(unlink(c.lock_file))fprintf(stderr,"WARNING: could not remove lock %s; verify no instance before manual removal\n",c.lock_file);
    if(ok)printf("Completed CSV: %s\n%s complete. CSV saved.\n",log.final,c.hardware?"Hardware acquisition":"Synthetic simulation");
    else fprintf(stderr,"RUN FAILED: do not use final CSV as this run's evidence; staging data: %s\n",log.partial);
    return interrupted?128+interrupted:ok?EXIT_SUCCESS:EXIT_FAILURE;
}
