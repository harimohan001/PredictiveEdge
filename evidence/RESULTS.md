# R6 target validation — consolidated results

Target identification supplied in terminal: `QNX localhost 8.0.0 2025/01/16-18:40:03EST RaspberryPi4B aarch64le`.

All five CSVs have a final `session_complete` EVENT. SAMPLE rows alone are used for statistics. Earlier physical CSVs were extracted from supplied console CSV output; the three demo CSVs are direct uploads. The earlier non-physical console record includes reconstructed portions.

| CSV | SAMPLE rows | NORMAL / WARNING / CRITICAL | RMS min–max (g) | Temperature min–max (°C) |
|---|---:|---|---|---|
| `r6_demo_vibration.csv` | 15 | 6 / 8 / 1 | 0.011000000–0.036000000 | 28.0000–28.0000 |
| `r6_demo_temperature.csv` | 15 | 6 / 8 / 1 | 0.011000000–0.011000000 | 29.0000–35.0000 |
| `r6_video_validation_01.csv` | 20 | 20 / 0 / 0 | 0.001639110–0.011166524 | 25.8750–25.9375 |
| `r6_sensor_val_baseline_01.csv` | 20 | 20 / 0 / 0 | 0.001591100–0.002690824 | 27.5000–27.5625 |
| `r6_sensor_val_fault_01.csv` | 20 | 17 / 3 / 0 | 0.001965499–0.011138248 | 27.5000–27.5625 |

## Prediction evidence
- Vibration: first trend alert sample 7, reading 0.018; warning threshold crossed at sample 11, critical sample 15. Sample timestamp lead to warning 4.000 s; to critical 8.000 s; decision timestamp lead to critical 8.000 s.
- Temperature: first trend alert sample 7, reading 30.1; warning threshold crossed at sample 12, critical sample 15. Sample timestamp lead to warning 5.000 s; to critical 8.000 s; decision timestamp lead to critical 8.000 s.

Physical response: window 7 at 20.190442574 s (decision 21.002268204 s), RMS 0.005860967 g, vibration slope 0.028293756 g/min; recovery at window 10. No critical crossing, so no physical threshold lead time can be calculated. GPIO result at session completion does not demonstrate a fault-triggered or physical stop.

Latest physical demo: 20/20 NORMAL, no confirmed trend alert, 200 frames per window reported; average sample interval 2.850 s, maximum recorded sample age 982.665 ms. Ten temperature retries reported, all recovered. No deadline guarantee or industrial false-alarm rate is inferred.

Total physical windows across the three files: 60 (12,000 IMU frames based on console reporting). Prior synthetic record: 114 samples in nine sessions; latest two demo runs add 30, for 144 synthetic samples across eleven sessions. Historical report reflects the earlier dataset.
