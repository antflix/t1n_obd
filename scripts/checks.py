#!/usr/bin/env python3
"""Offline checks; never contacts hardware or a vehicle."""
import json,pathlib,subprocess,sys,tempfile
ROOT=pathlib.Path(__file__).resolve().parents[1]
def run(*args,**kw):return subprocess.run(args,cwd=ROOT,check=True,**kw)
with tempfile.TemporaryDirectory(prefix='t1n-shared-checks-') as folder:
    for name in ['operator_runner','history_export','critical_alerts','monitor_dtc_diff','dtc_details','egs_freeze_frame_test','egs_freeze_store_test','history_storage','saved_values','startup_check','tpms','audible_tones','drive_log_sequence','drive_log_summary','self_update','bounded_json']:
        binary=str(pathlib.Path(folder)/name)
        run('g++','-std=c++17','-Wall','-Wextra','-Werror','-Itests/fakes','-Ifirmware/t1n_obd','tests/'+name+'.cpp','-o',binary)
        if name=='bounded_json':
            body=run(binary,capture_output=True).stdout
            data=json.loads(body)
            assert len(body)>8192 and len(data['items'])==500 and data['invalid'] is None
            assert data['items'][0]['label']=='quoted" \\ line\n tab\t CR\r \001 °C'
            print('Large streaming JSON (>8 KB), control escaping and bounded chunks PASS')
        else:run(binary)
run(sys.executable,'tests/operator_sources.py')
run(sys.executable,'tests/operator_http.py')
for test in ['us_units','shared_client','saved_client','fault_client','clear_feedback','fault_metrics','egs_freeze_format','audio_controls']:
    run('node','tests/'+test+'.cjs')
run(sys.executable,'tests/shared_source.py')
run(sys.executable,'tests/transport_isolation.py')
run(sys.executable,'tests/sensor_stream.py')
run(sys.executable,'tests/ram_logs.py')
run(sys.executable,'tests/automatic_monitor.py')
run(sys.executable,'tests/ignition_sleep.py')
run(sys.executable,'tests/fault_api.py')
run(sys.executable,'tests/fault_actions.py')
run(sys.executable,'tests/dtc_import.py')
run(sys.executable,'tests/dtc_package.py')
run(sys.executable,'tests/dtc_metrics.py')
run(sys.executable,'tests/dtc_pipeline.py')
run(sys.executable,'tests/fault_catalog.py')
run(sys.executable,'tests/cbf_executables.py')
run(sys.executable,'tests/cbf_coverage.py')
run(sys.executable,'tests/drb_abs.py')
run(sys.executable,'tests/abs_off_qualification.py')
run(sys.executable,'tests/abs_off_collector.py')
run(sys.executable,'tests/abs_pulse_qualification.py')
run(sys.executable,'tests/wheel_balance.py')
run(sys.executable,'tests/web_app.py')
run(sys.executable,'tests/update_publish.py')
run(sys.executable,'tests/end_turn_release_test.py')
print('Offline checks PASS')
