#include "capture_log.h"
#include <string.h>
#include <math.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <errno.h>
int capture_open(CaptureLog *l,const Config *c) {
    memset(l,0,sizeof(*l));const char *base=c->output?c->output:
        c->hardware?"/tmp/imu_hardware_log.csv":"/tmp/sensor_log.csv";
    for(unsigned i=0;i<1000;i++) {
        int n=i?snprintf(l->final,sizeof(l->final),"%s.run-%ld-%u.csv",base,(long)getpid(),i):
                snprintf(l->final,sizeof(l->final),"%s",base);
        if(n<0 || (size_t)n>=sizeof(l->final))return ENAMETOOLONG;
        n=snprintf(l->partial,sizeof(l->partial),"%s.partial",l->final);
        if(n<0 || (size_t)n>=sizeof(l->partial))return ENAMETOOLONG;
        struct stat st;
        if(lstat(l->final,&st)==0) {if(c->output)return EEXIST;else continue;}
        if(errno!=ENOENT)return errno;
        int fd=open(l->partial,O_WRONLY|O_CREAT|O_EXCL,0600);
        if(fd<0) {if(errno==EEXIST && !c->output)continue;return errno;}
        l->stream=fdopen(fd,"w");if(!l->stream){int e=errno;close(fd);return e;}
        if(fputs("window,elapsed_s,temperature_c,combined_vibration_rms_g,status,record_kind,mode,"
            "decision_elapsed_s,sample_age_ms,vibration_slope_g_per_min,temperature_slope_c_per_min,"
            "trend_ready,trend_alert,warning_count,clear_count,trend_count,motor_stop,reason,"
            "warning_vibration_g,critical_vibration_g,warning_temperature_c,critical_temperature_c,"
            "prediction_period_ms,warning_confirm,clear_confirm,trend_window,trend_confirm,"
            "vibration_rise_limit_g_per_min,temperature_rise_limit_c_per_min,stale_ms,temperature_enabled,gpio_stop_enabled,scenario,vibration_trend,temperature_trend\n",l->stream)==EOF || fflush(l->stream)) {
            int e=errno?errno:EIO;fclose(l->stream);l->stream=NULL;return e;
        }
        return 0;
    }
    return EEXIST;
}
static int number(FILE *f,double n) {return isfinite(n)?fprintf(f,"%.9f",n)<0:0;}
int capture_write(CaptureLog *l,const Config *c,const Event *e) {
    FILE *f=l->stream;if(!f)return EINVAL;
    const Assessment *a=&e->assessment;
    if(fprintf(f,"%zu,",e->number)<0 || number(f,e->sample.elapsed_s) || fputc(',',f)==EOF ||
       number(f,c->temperature?e->sample.temperature_c:NAN) || fputc(',',f)==EOF ||
       number(f,e->sample.vibration_rms_g) ||
       fprintf(f,",%s,%s,%s,%.9f,",health_name(a->health),e->is_sample?"SAMPLE":"EVENT",
               c->hardware?"EXPERIMENTAL_HARDWARE":"SYNTHETIC_SIMULATION",e->decision_elapsed_s)<0 ||
       number(f,e->sample_age_ms) || fputc(',',f)==EOF || number(f,a->vibration_slope_per_min) ||
       fputc(',',f)==EOF || number(f,a->temperature_slope_per_min))return EIO;
    if(fprintf(f,",%d,%d,%u,%u,%u,%s,%s,%.9f,%.9f,%.9f,%.9f,%u,%u,%u,%u,%u,%.9f,%.9f,%u,%d,%d,%s,%d,%d\n",
       a->trend_ready,a->upward_trend,a->warning_count,a->clear_count,a->trend_count,
       e->motor_state?e->motor_state:"UNKNOWN",e->reason,c->warn_vibration,c->critical_vibration,
       c->warn_temperature,c->critical_temperature,c->prediction_ms,c->warning_confirm,
       c->clear_confirm,c->trend_window,c->trend_confirm,c->vibration_rise_per_min,
       c->temperature_rise_per_min,c->stale_ms,c->temperature,c->enable_stop,c->hardware?"hardware":c->scenario,a->vibration_trend,a->temperature_trend)<0 || fflush(f))return EIO;
    return 0;
}
static int publish_copy(CaptureLog *l) {
    int input=open(l->partial,O_RDONLY);if(input<0)return errno;
    int output=open(l->final,O_WRONLY|O_CREAT|O_EXCL,0600);
    if(output<0){int e=errno;close(input);return e;}
    int e=0;char b[4096];
    for(;;) {
        ssize_t n=read(input,b,sizeof(b));if(n<0){if(errno==EINTR)continue;e=errno;break;}if(!n)break;
        ssize_t offset=0;
        while(offset<n) {
            ssize_t w=write(output,b+offset,(size_t)(n-offset));
            if(w<0 && errno==EINTR)continue;
            if(w<=0){e=w<0?errno:EIO;break;}offset+=w;
        }
        if(e)break;
    }
    if(close(input) && !e)e=errno;
    if(close(output) && !e)e=errno;
    if(e){if(unlink(l->final))fprintf(stderr,"INCOMPLETE final output could not be removed: %s\n",l->final);return e;}
    if(unlink(l->partial))fprintf(stderr,"Completed CSV saved; duplicate staging retained: %s\n",l->partial);
    return 0;
}
int capture_finish(CaptureLog *l,bool success) {
    if(!l->stream)return EINVAL;
    int e=0;
    if(fclose(l->stream))e=errno?errno:EIO;
    l->stream=NULL;
    if(success && !e)e=publish_copy(l);
    return e;
}
