# Offline demonstration narration (approximately 2 min 35 sec)

Use your own recorded clips. Do not show passwords, host keys, personal information or unauthorized branding. Keep the synthetic and physical footage labeled separately.

**0:00–0:20 — Problem and objective.** Unexpected equipment deterioration can interrupt production. PredictiveMaintenance R6 is a QNX-based monitoring prototype designed to identify sustained changes in vibration and temperature before experimental alarm thresholds are reached.

**0:20–0:45 — Setup and architecture.** This is our Raspberry Pi 4 running QNX Neutrino 8.0.0 on ARM64. The application collects vibration and temperature measurements, extracts RMS features, and passes timestamped samples to a periodic prediction task. The alert, prediction and sensor threads run with verified Round Robin priorities of 21, 20 and 10 respectively.

**0:45–1:05 — Live hardware recording.** Here the application collects real sensor data with motor control disabled. Each vibration acquisition window contains 200 IMU frames. All twenty windows in this latest recording completed with normal status and stable temperature readings.

**1:05–1:40 — Synthetic prediction recording.** These are controlled software-only simulations, with no physical sensor or GPIO actions. A five-sample regression window and persistence checks detect sustained upward trends. The vibration alert appears at 0.018 g, before the 0.026 g warning threshold. The temperature alert appears at 30.1 degrees Celsius, before 32 degrees. In both test scenarios, the alert precedes the critical threshold by about eight seconds.

**1:40–2:10 — Results.** All eight simulation scenarios passed, including transient spike rejection, warning recovery and invalid sensor handling. Across three physical sessions we collected sixty sensor windows. In an earlier real-sensor experiment, the software identified an increasing vibration trend at window seven and returned to normal at window ten. CSV logging preserves the evidence for analysis.

**2:10–2:35 — Conclusion.** The prototype demonstrates real-time data acquisition, interpretable trend analysis and proactive alerts on QNX. The thresholds remain experimental, and the simulated lead time is not a claim of real machine-failure prediction. The system provides a reproducible foundation for condition monitoring and further industrial validation.
