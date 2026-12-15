# PredictiveMaintenance R6

Real-time industrial equipment condition monitoring prototype for QNX Neutrino 8.0.0. Developed in C11 with physical vibration/temperature acquisition, persistent statistical trend detection, prioritized tasks, console alerts and timestamped CSV records.

\## Project Demonstration



Watch PredictiveEdge running on QNX 8.0 with Raspberry Pi 4, featuring physical sensor monitoring, predictive alerts and real-time scheduling.



\[!\[Watch PredictiveEdge Demo](https://img.youtube.com/vi/6pFkztx9bOg/0.jpg)](https://youtu.be/6pFkztx9bOg)



\[Watch the demonstration on YouTube](https://youtu.be/6pFkztx9bOg)

## Verified platform

* QNX 8.0.0, Raspberry Pi 4 Model B, AArch64 little-endian (`aarch64le`).
* QNX Momentics / SDP 8.0 toolchain; Makefile selects `qcc -Vgcc\_ntoaarch64le` for the default architecture.
* Target console reported SCHED\_RR: alert 21, prediction 20, sensor 10.

## Architecture

`src/sensor/` acquires samples from physical or synthetic sources. `src/processing/feature\_extraction.c` calculates vibration RMS. `src/common/sample\_queue.c` and `src/runtime/event\_queue.c` provide inter-task communication. `src/prediction/health.c` uses a five-sample timestamped OLS regression window by default, requiring the latest value above its mean, at least two increases within the window, and three successive qualifying decisions for the same sensor. The prediction task runs on a monotonic absolute timer (`src/common/periodic.c`, default 1000 ms); alerts and capture logging provide observable state changes. `src/runtime/thread\_setup.c` configures thread scheduling. `src/runtime/pipeline.c` coordinates the prediction and output pipeline.

## Build

Import the existing project in QNX Momentics, select `aarch64le-debug`, clean and build. Alternatively, from a configured QNX SDP 8.0 build environment with GNU make, run:

```sh
make PLATFORM=aarch64le BUILD\_PROFILE=debug
```

Expected output: `build/aarch64le-debug/PredictiveMaintenance`. Confirm the binary is AArch64, not x86-64, before deployment. No compiled QNX executable is included here.

## Software-only verification on QNX

Use the deployed ARM64 executable and a new writable output filename on each run. These scenarios do not read hardware or issue GPIO actions. Keep motor power disconnected. The optional `--require-rt` flag requests verified scheduling; use it only in an authorized lab environment with appropriate permissions.

```sh
/tmp/PredictiveMaintenance --help
/tmp/PredictiveMaintenance --simulation --scenario vibration-rise --output /tmp/r6\_vibration\_review.csv
/tmp/PredictiveMaintenance --simulation --scenario temperature-rise --output /tmp/r6\_temperature\_review.csv
```

Other scenarios: `legacy`, `normal`, `transient-spike`, `warning-recovery`, `critical`, `sensor-error`. The `legacy` sequence intentionally retains fault states. For host-side software tests, `make test-host` runs mock-driver tests on Linux with a C compiler and Python 3; host mock builds are not QNX target binaries.

## Measured results

* Eight synthetic scenarios passed on target; repeat runs verified RTOS scheduling. The two latest predictive scenarios each show about 8 s of sample-to-sample and decision-to-decision lead time before experimental critical thresholds.
* Three physical sessions: 60 acquisition windows, 12,000 IMU frames reported in console logs. Two stationary runs had 20/20 NORMAL samples each; a separate response run produced a real-sensor vibration trend warning and recovery without reaching a critical threshold.
* Original R6 `TEST\_REPORT.md` and `START\_HERE.md` describe the historical pre-target build stage. The current target evidence is in `evidence/RESULTS.md`.
* `docs/` contains the earlier report and figures (before the final demo session). `evidence/` contains target CSVs and earlier console logs. `validation/` contains the original host mock-test artifacts, not physical data.

## Scope

Experimental thresholds and synthetic threshold-crossing lead time are not validated machine-failure predictions, remaining useful life estimates or a certified protective interlock. The physical sensor model identification remains unverified (IMU identity 0x70); the temperature driver recovered from timing retries. Physical temperature-rise prediction and critical-condition actuation were not established. SW-420 was not integrated. Physical testing requires qualified lab supervision; software-only scenarios suffice to demonstrate the decision logic.

## Distribution

Private working package for review. Source rights and third-party notices must be checked before choosing an open-source license or distributing publicly. No license has been added without the rights holder's authorization. Any competition participation requires confirmation of entrant eligibility under the official rules.

