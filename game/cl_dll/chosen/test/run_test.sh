#!/bin/sh
# Builds test_online and runs a host and a player through a local relay server.
# RELAY=path/to/NotBlood-Chosen/server/relay.py (needs python3 with aiohttp)
set -e
cd "$(dirname "$0")"
RELAY=${RELAY:-../../../../../NotBlood-Chosen/server/relay.py}
OUT=${TMPDIR:-/tmp}/hlc-test
mkdir -p "$OUT"
g++ -std=c++17 -O1 -Istub -I.. -o "$OUT/test_online" test_online.cpp ../online.cpp ../netrelay.cpp -lpthread
PORT=8722 BLOOD_KEY=k PUBLIC=1 WEB_UPDATE_HOURS=0 DATA_DIR="$OUT/data" python3 "$RELAY" > "$OUT/relay.log" 2>&1 &
relay=$!
trap 'kill $relay 2>/dev/null' EXIT
sleep 2
"$OUT/test_online" host 127.0.0.1:8722 27999 > "$OUT/host.log" 2>&1 &
host=$!
sleep 2
"$OUT/test_online" join 127.0.0.1:8722
wait $host && echo "host and player: OK"
