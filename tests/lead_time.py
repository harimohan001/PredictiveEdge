"""Report lead time using decision timestamps from a single completed CSV."""
import csv,sys
with open(sys.argv[1],newline='') as f: rows=list(csv.DictReader(f))
if not rows or rows[-1]['reason']!='session_complete': raise SystemExit('Not a completed session')
samples=[r for r in rows if r['record_kind']=='SAMPLE']
for channel,reading,limit in [('vibration','combined_vibration_rms_g','warning_vibration_g'),('temperature','temperature_c','warning_temperature_c')]:
    early=next((r for r in samples if r['status']=='WARNING' and r.get(channel+'_trend')=='1' and r[reading] and float(r[reading])<float(r[limit])),None)
    critical=next((r for r in samples if r['status']=='CRITICAL'),None)
    if early and critical and int(early['window'])<int(critical['window']):
        print(f'{channel}: early sample {early["window"]}, critical sample {critical["window"]}, decision lead time {float(critical["decision_elapsed_s"])-float(early["decision_elapsed_s"]):.3f} s')
    else: print(f'{channel}: no qualifying early-warning/critical pair')
