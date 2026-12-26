#!/bin/bash
set -euo pipefail

PROJECT_ROOT=/home/pi/code_cc/test_project/QT_codex2
TEST_DIR="$PROJECT_ROOT/tests"
MOUNT_DIR=/media/pi/CODEX_TEST_USB
SOURCE_DB="$HOME/.local/share/PressureMonitor/manual/manual_slot_01.sqlite"

cleanup() {
    if mountpoint -q "$MOUNT_DIR"; then
        sudo -n umount "$MOUNT_DIR" || true
    fi
    sudo -n rmdir "$MOUNT_DIR" 2>/dev/null || true
}
trap cleanup EXIT

if mountpoint -q "$MOUNT_DIR"; then
    echo "Refusing to reuse an existing mount: $MOUNT_DIR" >&2
    exit 3
fi

sudo -n mkdir -p "$MOUNT_DIR"
sudo -n mount -t tmpfs -o size=64m,uid=1000,gid=1000,mode=0755 tmpfs "$MOUNT_DIR"

cd "$TEST_DIR"
qmake RecordExporterIntegrationTest.pro
make -j4

SAMPLE_COUNT=$(python3 - "$SOURCE_DB" <<'PY'
import sqlite3, sys
with sqlite3.connect('file:' + sys.argv[1] + '?mode=ro', uri=True) as db:
    print(db.execute('select count(*) from samples').fetchone()[0])
PY
)

./record_exporter_integration_test "$SOURCE_DB" "$SAMPLE_COUNT" "$MOUNT_DIR"

EXPORT_DIR=$(find "$MOUNT_DIR/PressureMonitorExport" -mindepth 2 -maxdepth 2 -type d -name 'slot_01_*' | head -n 1)
if [ -z "$EXPORT_DIR" ]; then
    echo "Export directory not found" >&2
    exit 4
fi

python3 - "$EXPORT_DIR" "$SAMPLE_COUNT" "$SOURCE_DB" <<'PY'
import csv, hashlib, json, os, sqlite3, sys
folder, expected_text, source_db = sys.argv[1:]
expected = int(expected_text)
csv_path = os.path.join(folder, 'pressure_data.csv')
sqlite_path = os.path.join(folder, 'pressure_record.sqlite')
manifest_path = os.path.join(folder, 'manifest.json')
readme_path = os.path.join(folder, 'README.txt')
for path in (csv_path, sqlite_path, manifest_path, readme_path):
    assert os.path.isfile(path), path
with open(csv_path, 'r', encoding='utf-8-sig', newline='') as f:
    rows = list(csv.reader(f))
assert len(rows) - 1 == expected, (len(rows) - 1, expected)
assert rows[0] == ['timestamp','timestamp_ms','sequence','raw_pressure_kpa','pressure_kpa','full_scale_kpa','percentage_fs','tare_offset_kpa','display_unit','alarm_level','data_quality','source_type','serial_connected','overload']
with sqlite3.connect('file:' + sqlite_path + '?mode=ro', uri=True) as db:
    copied_count = db.execute('select count(*) from samples').fetchone()[0]
assert copied_count == expected, (copied_count, expected)
with open(manifest_path, 'r', encoding='utf-8') as f:
    manifest = json.load(f)
assert int(manifest['sample_count']) == expected
files = {item['name']: item for item in manifest['files']}
def sha256(path):
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        for block in iter(lambda: f.read(1024 * 1024), b''):
            h.update(block)
    return h.hexdigest()
assert files['pressure_data.csv']['sha256'] == sha256(csv_path)
assert files['pressure_record.sqlite']['sha256'] == sha256(sqlite_path)
assert files['pressure_record.sqlite']['source_sha256'] == sha256(source_db)
print('VERIFIED_EXPORT_DIR=' + folder)
print('VERIFIED_ROWS=' + str(expected))
print('CSV_SHA256=' + files['pressure_data.csv']['sha256'])
print('SQLITE_SHA256=' + files['pressure_record.sqlite']['sha256'])
PY

find "$MOUNT_DIR/PressureMonitorExport" -maxdepth 4 -type f -printf '%P %s bytes\n' | sort