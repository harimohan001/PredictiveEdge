#include "sensor_sim.h"
#include "../processing/feature_extraction.h"
#include <math.h>
#include <string.h>

/*
 * Simulation inputs:
 * temperature and amplitude of a synthetic acceleration
 * waveform. These are not physical sensor measurements.
 */
typedef struct {
    double temperature_c;
    double amplitude_g;
} SimulationCase;

/* Synthetic scenario, chosen to exercise the EXPERIMENTAL default limits.
 * Physical sensor acquisition is never used in this mode. */
static const SimulationCase simulation_cases[] = {
    {29.5,.011},{29.5,.011},{29.5,.011},
    {29.5,.020},{29.5,.020},{29.5,.020}, /* warning persistence */
    {29.5,.030},                       /* exact inclusive critical */
    {29.5,.011},{29.5,.011},{29.5,.011}, /* recovery, motor stays latched */
    {32.0,.011},{32.0,.011},{32.0,.011},
    {35.0,.011},                       /* exact inclusive temperature */
    {29.5,.011},{29.5,.011},{29.5,.011},
    {NAN,.011},
    {29.5,.011},{29.5,.011},{29.5,.011},
    {29.0,.011},{29.05,.0112},{29.10,.0114},{29.15,.0116},
    {29.20,.0118},{29.25,.012},{29.30,.0122},{29.35,.0124}
};

/* Independent deterministic fixtures; values are synthetic, not fault evidence. */
static const SimulationCase normal[] = {{28,.011},{28,.0111},{28,.0109},{28,.011},{28,.011},{28,.0111},{28,.0109},{28,.011},{28,.011},{28,.011}};
static const SimulationCase vibration[] = {{28,.011},{28,.011},{28,.011},{28,.012},{28,.014},{28,.016},{28,.018},{28,.020},{28,.022},{28,.024},{28,.026},{28,.028},{28,.030},{28,.033},{28,.036}};
static const SimulationCase temperature[] = {{29,.011},{29,.011},{29,.011},{29.2,.011},{29.5,.011},{29.8,.011},{30.1,.011},{30.4,.011},{30.7,.011},{31,.011},{31.5,.011},{32,.011},{33,.011},{34,.011},{35,.011}};
static const SimulationCase spike[] = {{28,.011},{28,.011},{28,.011},{28,.011},{28,.024},{28,.011},{28,.011},{28,.011},{28,.011},{28,.011}};
static const SimulationCase recovery[] = {{28,.011},{28,.027},{28,.027},{28,.027},{28,.011},{28,.011},{28,.011},{28,.011},{28,.011}};
static const SimulationCase critical[] = {{28,.011},{28,.035},{28,.011},{28,.011},{28,.011},{28,.011}};
static const SimulationCase sensor_error[] = {{28,.011},{NAN,.011},{28,.011},{28,.011},{28,.011}};
static const SimulationCase *select_cases(const char *name, size_t *count) {
    *count=0;
    if (!name) return NULL;
#define CASE(n,a) if (!strcmp(name,n)) { *count=sizeof(a)/sizeof(a[0]); return a; }
    CASE("legacy",simulation_cases)
    CASE("normal",normal)
    CASE("vibration-rise",vibration)
    CASE("temperature-rise",temperature)
    CASE("transient-spike",spike)
    CASE("warning-recovery",recovery)
    CASE("critical",critical)
    CASE("sensor-error",sensor_error)
#undef CASE
    return NULL;
}
size_t sensor_sim_count(const char *scenario) { size_t n; (void)select_cases(scenario,&n); return n; }
bool sensor_sim_read(const char *scenario, size_t index, SensorSample *sample) {
    size_t n; const SimulationCase *cases=select_cases(scenario,&n);
    if (!sample || !cases || index>=n) return false;
    const SimulationCase *test=&cases[index];
    sample->temperature_c = test->temperature_c;
    sample->elapsed_s = 0.0;
    sample->vibration_rms_g = NAN;

    /*
     * A negative amplitude is an intentionally invalid
     * simulation input. Computed RMS cannot be negative.
     */
    if (!isfinite(test->amplitude_g) ||
        test->amplitude_g < 0.0) {
        return true;
    }

    const double amplitude = test->amplitude_g;

    /* Four synthetic acceleration samples on one axis. */
    const double acceleration_g[] = {
        amplitude,
        -amplitude,
        amplitude,
        -amplitude
    };

    double rms_g;

    if (feature_vibration_rms_g(acceleration_g, 4, &rms_g)) {
        sample->vibration_rms_g = rms_g;
    }

    /*
     * A valid index was read. If feature calculation failed,
     * RMS remains NAN and health.c reports SENSOR_ERROR.
     */
    return true;
}
