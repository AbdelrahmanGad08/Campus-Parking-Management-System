#!/bin/sh
# Proves the QR codes drawn by the page can be scanned: node draws them, OpenCV reads them back.
set -e
cd "$(dirname "$0")/../.."
dir=$(mktemp -d)
node tests/automated/web/qr_check.js "$dir"
python3 -I - "$dir" <<'PY'
import sys, json, cv2
d = sys.argv[1]
texts = json.load(open(d + '/list.json'))
std = cv2.QRCodeDetector()
aruco = cv2.QRCodeDetectorAruco()      # OpenCV's two readers: the older one sometimes fails to find a perfectly good code
bad = 0
std_misses = 0
for i, t in enumerate(texts):
    img = cv2.imread(f'{d}/q{i}.pgm', 0)
    by_std = std.detectAndDecode(img)[0] == t
    by_aruco = aruco.detectAndDecode(img)[0] == t
    std_misses += 0 if by_std else 1
    if not (by_std or by_aruco):
        bad += 1
        print('FAIL', len(t), repr(t[:20]))
print(f'{len(texts) - bad}/{len(texts)} QR codes decoded correctly ({std_misses} needed the second reader)')
sys.exit(1 if bad else 0)
PY
