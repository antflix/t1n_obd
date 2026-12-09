"""Integration contracts: one source for recorded data, assets and sensor enumeration."""
import importlib.util,pathlib,re,json,hashlib,gzip
ROOT=pathlib.Path(__file__).resolve().parents[1]
def read(name):return (ROOT/name).read_text()
history=read('firmware/t1n_obd/36_history.ino')
mobile=read('firmware/t1n_obd/50_scanner_ui.ino')
pi=read('firmware/sdcard/pi.html')
client=read('firmware/sdcard/t1n-data.js')
routes=read('firmware/t1n_obd/90_setup.ino')
sensors=read('firmware/t1n_obd/30_modules.ino')
for obsolete in ['SPIFFS','hUsingSD','hFs','historyDataJson']:
    assert obsolete not in history,obsolete
for obsolete in ['rememberItems','seenSamples','multiBrowserPoints','function multiSeries','trendRange="live"','source:\'browser\'','Flash history']:
    assert obsolete not in mobile,obsolete
for page in [mobile,pi]:assert '<script src="/t1n-data.js"></script>' in page
for source in [sensors,history]:
    assert 'web.setContentLength(CONTENT_LENGTH_UNKNOWN)' in source
    assert 'web.sendContent' in source and 'web.sendContent("")' in source
    assert 'sendScannerJson' not in source
for removed in ['bounded_http.h','http_json.h','http_scanner.h']:
    assert not (ROOT/'firmware/t1n_obd'/removed).exists()
assert 'httpMetrics' not in sensors
assert 'char buffer_[256]' in read('firmware/t1n_obd/bounded_json.h')
assert 'sensorsJson' not in sensors and 'String valueJson(' not in sensors
assert 'template <typename Add> void forEachSensor' in sensors
assert 'void historyObserveSensors()' in sensors and 'void sensorsSend()' in sensors
assert 'historyQueryTick();' in routes and 'historyDataSend(' in routes
assert '/api/module/select' not in routes
spec=importlib.util.spec_from_file_location('package_web',ROOT/'scripts/package_web.py')
package=importlib.util.module_from_spec(spec);spec.loader.exec_module(package)
assets=package.assets();manifest=json.loads(assets['www/manifest.json'])
assert set(assets)=={'www/index.html','www/advanced.html','www/pi.html.gz','www/troubleshoot.html.gz','www/t1n-ui.js.gz','www/manifest.json','www/operator-tests.json','www/operator-tests.js','www/operator-tests.css'}
assert manifest['historySchema']==1
for name,digest in manifest['sha256'].items():assert hashlib.sha256(assets[name]).hexdigest()==digest
assert gzip.decompress(assets['www/pi.html.gz'])==(ROOT/'firmware/sdcard/pi_bundle.html').read_bytes()
print('One SD history source, canonical sensor visitor, matching UI package and read-only module browsing PASS')

# WebServer.streamFile already sets gzip from the .gz filename.
sd=read('firmware/t1n_obd/37_sd_storage.ino')
serve=sd[sd.index('bool sdServePage('):sd.index('bool sdTestCard(')]
assert 'Content-Encoding' not in serve

for page in [mobile,pi]:
    assert '<script src="/t1n-ui.js"></script>' in page
    assert '<link rel="stylesheet" href="/t1n-ui.css">' in page
assert 'renderHistorySvg' not in client+mobile
assert "from 'echarts/" not in read('firmware/sdcard/pi_live.js')
assert 'T1NCharts.create' in mobile and 'T1NCharts.create' in read('firmware/sdcard/pi_live.js')
assert gzip.decompress(assets['www/t1n-ui.js.gz'])==(ROOT/'firmware/sdcard/t1n-ui.bundle.js').read_bytes()
assert 'application/javascript; charset=utf-8' in routes
print('Shared theme, single ECharts runtime and no legacy SVG renderer PASS')
