"""Integration contracts: one source for recorded data and sensor enumeration."""
import pathlib
ROOT=pathlib.Path(__file__).resolve().parents[1]
def read(name):return (ROOT/name).read_text()
history=read('firmware/t1n_obd/36_history.ino')
routes=read('firmware/t1n_obd/90_setup.ino')
sensors=read('firmware/t1n_obd/30_modules.ino')
for obsolete in ['SPIFFS','hUsingSD','hFs','historyDataJson']:
    assert obsolete not in history,obsolete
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
# Only the AntLink app and the plain /wifi and /update fallbacks are served as pages.
assert not (ROOT/'firmware/t1n_obd/50_scanner_ui.ino').exists()
for route in ['"/classic"','"/advanced"','"/pi"','"/t1n-ui.js"','"/t1n-ui.css"','"/t1n-data.js"','"/operator-tests.js"','"/api/update-latest"']:
    assert route not in routes,route
assert '"/drives",HTTP_GET' not in read('firmware/t1n_obd/38_drive_log.ino')
for source in (ROOT/'firmware/t1n_obd').glob('*.ino'):
    text=source.read_text()
    for symbol in ['sdServePage','scannerPage','advancedPage','fetchLatestManifest','installFirmwareFromUrl']:
        assert symbol not in text,(source.name,symbol)
print('Shared data source and served-page contracts PASS')
