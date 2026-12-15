"""Host-only integration tests. Mock sensors, no physical GPIO actions."""
import csv, os, subprocess, sys, tempfile
from pathlib import Path
exe=str(Path(sys.argv[1]).resolve())
with tempfile.TemporaryDirectory() as directory:
    root=Path(directory)
    def run(name,args,fail=None,ok=True):
        path=root/(name+'.csv'); lock=root/(name+'.lock')
        env=os.environ.copy(); env.pop('PM_TEST_FAIL',None)
        if fail: env['PM_TEST_FAIL']=fail
        p=subprocess.run([exe,*args,'--output',str(path),'--lock-file',str(lock),'--no-rt','--prediction-period-ms','20','--simulation-period-ms','50'],env=env,capture_output=True,text=True,timeout=15)
        assert (p.returncode==0)==ok,(name,p.stdout,p.stderr)
        assert not lock.exists(),name
        if not ok:
            assert not path.exists(),name
            return [],p.stdout
        with path.open() as f: rows=list(csv.DictReader(f))
        assert all(None not in r and None not in r.values() for r in rows),name
        assert rows[-1]['reason']=='session_complete'
        assert all(r['gpio_stop_enabled']=='0' for r in rows)
        return [r for r in rows if r['record_kind']=='SAMPLE'],p.stdout
    for name in ['normal','vibration-rise','temperature-rise','transient-spike','warning-recovery','critical','sensor-error','legacy']:
        rows,out=run(name,['--simulation','--scenario',name]); states=[r['status'] for r in rows]
        assert all(r['scenario']==name for r in rows)
        if name in ('normal','transient-spike'): assert set(states)=={'NORMAL'},(name,states)
        if name in ('vibration-rise','temperature-rise'):
            channel=name.split('-')[0]; field='combined_vibration_rms_g' if channel=='vibration' else 'temperature_c'; limit=.026 if channel=='vibration' else 32
            early=next(r for r in rows if r['status']=='WARNING' and r[channel+'_trend']=='1'); critical=next(r for r in rows if r['status']=='CRITICAL')
            assert float(early[field])<limit and int(early['window'])<int(critical['window'])
            assert '[PREDICTIVE ALERT]' in out
            print(f'{name}: early sample {early["window"]}, critical sample {critical["window"]}; accelerated host test')
        if name=='warning-recovery': assert 'WARNING_PENDING' in states and 'WARNING' in states and states[-1]=='NORMAL',states
        if name=='critical': assert states[1:]==['CRITICAL']*(len(states)-1),states
        if name=='sensor-error': assert states[1:]==['SENSOR_ERROR']*(len(states)-1),states
        if name=='legacy': assert len(rows)==29
        print(name+': PASS')
    for mode in ['--hardware','--imu-only']:
        rows,_=run(mode[2:],[mode]);assert len(rows)==5 and all(r['status']=='NORMAL' for r in rows)
        if mode=='--imu-only': assert all(r['temperature_c']=='' for r in rows)
        print(mode+' mocked: PASS')
    for fault in ['imu-open','temp-open','imu-read','temp-read','imu-nan','temp-nan','imu-close','temp-close']:
        run(fault,['--hardware'],fault,False); print(fault+' mocked: PASS')
    for i,args in enumerate([['--scenario','bad'],['--hardware','--scenario','normal'],['--simulation','--enable-motor-stop'],['--unknown']]):
        run('invalid'+str(i),args,ok=False)
    print('CLI rejection: PASS')
