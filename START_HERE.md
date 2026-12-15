# PredictiveMaintenance R6 — PS 35

This is a source release for QNX Neutrino on Raspberry Pi 4, retaining the original Momentics project name, C11 implementation, Makefile and project metadata. Old compiled binaries and the obsolete nested project were removed to prevent accidental deployment of R5. The original ZIP is the backup.

## Import and build
1. Extract this ZIP into a new directory. Keep the original R5 project separately backed up.
2. In Momentics, use a new workspace (or close/remove the old project from the workspace without deleting its files). File > Import > General > Existing Projects into Workspace; select the extracted PredictiveMaintenance directory.
3. Select the aarch64le-debug build configuration. Clean and build. Resolve any compiler errors before deployment. The new executable should be build/aarch64le-debug/PredictiveMaintenance.
4. Transfer the new executable to the target using the existing Target Navigator. Verify the R6 banner with a software-only simulation. Do not use old binaries. Keep the motor power disconnected during all software validation.

## Software-only QNX validation
Use unique CSV filenames for each run. No physical sensor or GPIO actions are enabled by simulation.

```
/tmp/PredictiveMaintenance --simulation --scenario vibration-rise --require-rt --output /tmp/r6_vibration_01.csv
/tmp/PredictiveMaintenance --simulation --scenario temperature-rise --require-rt --output /tmp/r6_temperature_01.csv
/tmp/PredictiveMaintenance --simulation --scenario normal --require-rt --output /tmp/r6_normal_01.csv
/tmp/PredictiveMaintenance --simulation --scenario transient-spike --require-rt --output /tmp/r6_spike_01.csv
```

Other scenarios: warning-recovery, critical, sensor-error, legacy (default). `--windows` remains hardware-only. `--help` lists options. Require-RT verifies requested scheduling can be created; inspect actual policy/priority in output (sensor 10, prediction 20, alert 21). On host, `--no-rt` is used for functional testing only.

The rising scenarios should produce WARNING before warning threshold crossing and CRITICAL at sample 15 with default experimental thresholds. Observe actual timestamps; do not assume exact lead time. Use `python3 tests/lead_time.py <csv>` on laptop to calculate decision-to-decision lead time. This is threshold-crossing lead time in a synthetic test, not remaining useful life or measured fault prediction.

## Host tests
On Linux with GCC/cc and Python 3: `make test-host`. Host builds substitute mock sensor drivers; never deploy them. The actual QNX ARM64 cross compiler is not bundled. QNX build, RT scheduling and physical sensor validation remain pending.

## Scope
The physical sensor drivers and motor-control code are retained. R6 adds no motor startup capability. Hardware protection is not certified. No physical motor test is required to validate the virtual trend scenarios. A lab supervisor must independently validate the physical system. SW-420 is not integrated; document/obtain approval for using MPU6050 alone. No ML or RUL prediction is claimed.
