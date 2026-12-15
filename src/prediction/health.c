#include "health.h"
#include <math.h>
#include <string.h>
const char *health_name(Health h) {
    switch(h) {
    case HEALTH_NORMAL:return "NORMAL";
    case HEALTH_WARNING_PENDING:return "WARNING_PENDING";
    case HEALTH_WARNING:return "WARNING";
    case HEALTH_CRITICAL:return "CRITICAL";
    case HEALTH_SENSOR_ERROR:return "SENSOR_ERROR";
    default:return "MONITOR_ERROR";
    }
}
void health_reset(HealthModel *m) {memset(m,0,sizeof(*m));m->state=HEALTH_NORMAL;}
static unsigned inc(unsigned x) {return x<1000000 ? x+1:x;}
Assessment health_update(HealthModel *m,const Config *c,const SensorSample *s) {
    Assessment a={.valid=false,.vibration_slope_per_min=NAN,.temperature_slope_per_min=NAN,
                  .reason="invalid_sensor_record"};
    bool temp_ok=!c->temperature || (isfinite(s->temperature_c) && s->temperature_c>=-55 && s->temperature_c<=125);
    if(!temp_ok || !isfinite(s->vibration_rms_g) || s->vibration_rms_g<0 ||
       !isfinite(s->elapsed_s) || s->elapsed_s<0 ||
       (m->count && s->elapsed_s<=m->history[m->count-1].elapsed_s)) {
        health_reset(m);m->state=HEALTH_SENSOR_ERROR;a.health=m->state;return a;
    }
    a.valid=true;
    if(m->count==c->trend_window) {
        memmove(m->history,m->history+1,(m->count-1)*sizeof(*m->history));m->count--;
    }
    m->history[m->count++]=*s;
    bool vibration_rising=false, temperature_rising=false;
    if(m->count==c->trend_window) {
        double sx=0,sy=0,st=0,sxx=0,sxy=0,sxt=0;
        double t0=m->history[0].elapsed_s;
        for(unsigned i=0;i<m->count;i++) {
            double x=(m->history[i].elapsed_s-t0)/60.0;
            sx+=x;sy+=m->history[i].vibration_rms_g;
            if(c->temperature) st+=m->history[i].temperature_c;
        }
        double mx=sx/m->count,my=sy/m->count,mt=st/m->count;
        for(unsigned i=0;i<m->count;i++) {
            double x=(m->history[i].elapsed_s-t0)/60.0-mx;
            sxx+=x*x;sxy+=x*(m->history[i].vibration_rms_g-my);
            if(c->temperature) sxt+=x*(m->history[i].temperature_c-mt);
        }
        if(sxx>0 && isfinite(sxx)) {
            a.vibration_slope_per_min=sxy/sxx;
            a.temperature_slope_per_min=c->temperature?sxt/sxx:NAN;
            a.trend_ready=isfinite(a.vibration_slope_per_min) &&
                (!c->temperature || isfinite(a.temperature_slope_per_min));
            unsigned vr=0,tr=0;
            for(unsigned i=1;i<m->count;i++) {
                if(m->history[i].vibration_rms_g>m->history[i-1].vibration_rms_g+1e-12) vr++;
                if(c->temperature && m->history[i].temperature_c>m->history[i-1].temperature_c+1e-12) tr++;
            }
            vibration_rising=a.trend_ready && a.vibration_slope_per_min>=c->vibration_rise_per_min && s->vibration_rms_g>my && vr>=2;
            temperature_rising=a.trend_ready && c->temperature && a.temperature_slope_per_min>=c->temperature_rise_per_min && s->temperature_c>mt && tr>=2;
        }
    }
    m->vibration_count=vibration_rising?inc(m->vibration_count):0;
    m->temperature_count=temperature_rising?inc(m->temperature_count):0;
    m->trend_count=m->vibration_count>m->temperature_count?m->vibration_count:m->temperature_count;
    a.vibration_trend=m->vibration_count>=c->trend_confirm;
    a.temperature_trend=m->temperature_count>=c->trend_confirm;
    a.upward_trend=a.vibration_trend || a.temperature_trend;
    bool critical=s->vibration_rms_g>=c->critical_vibration ||
                    (c->temperature && s->temperature_c>=c->critical_temperature);
    bool warning=s->vibration_rms_g>=c->warn_vibration ||
                    (c->temperature && s->temperature_c>=c->warn_temperature);
    if(critical) {
        m->state=HEALTH_CRITICAL;m->clear_count=0;m->warning_count=0;
        a.reason="critical_threshold_inclusive";
    } else if(warning || a.upward_trend) {
        m->clear_count=0;m->warning_count=inc(m->warning_count);
        if(m->state!=HEALTH_CRITICAL && m->state!=HEALTH_SENSOR_ERROR)
            m->state=(m->warning_count>=c->warning_confirm || a.upward_trend)?HEALTH_WARNING:HEALTH_WARNING_PENDING;
        a.reason=warning?"warning_threshold_persistence":a.vibration_trend && a.temperature_trend?"predictive_both_trends":a.vibration_trend?"predictive_vibration_trend":"predictive_temperature_trend";
    } else {
        m->warning_count=0;m->clear_count=inc(m->clear_count);
        /* Safety faults are latched for this run. Clearing the measured
         * condition does not automatically clear a critical/sensor fault. */
        if (m->state != HEALTH_CRITICAL &&
            m->state != HEALTH_SENSOR_ERROR &&
            m->state != HEALTH_MONITOR_ERROR) {
            if (m->state == HEALTH_WARNING_PENDING ||
                m->clear_count >= c->clear_confirm) {
                m->state = HEALTH_NORMAL;
            }
        }

        if (m->state == HEALTH_CRITICAL) {
            a.reason = "critical_state_latched";
        } else if (m->state == HEALTH_SENSOR_ERROR) {
            a.reason = "sensor_error_state_latched";
        } else if (m->state == HEALTH_MONITOR_ERROR) {
            a.reason = "monitor_error_state_latched";
        } else {
            a.reason = m->state == HEALTH_NORMAL
                ? "within_experimental_limits"
                : "awaiting_clear_persistence";
        }
    }
    a.health=m->state;a.warning_count=m->warning_count;a.clear_count=m->clear_count;
    a.trend_count=m->trend_count;return a;
}
