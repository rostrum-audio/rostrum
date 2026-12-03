#!/bin/sh
# A Rostrum whose session bus goes away must still quit on SIGTERM, and must not crash. It runs on
# its own dbus-daemon, which this script kills, offscreen, with no PipeWire and a throwaway config.
# It never reaches the desktop's own session bus or a Rostrum already running there.
#
#   tests/session-bus-lost.sh build/src/app/rostrum running|startup QT_VERSION
#
# running  the bus goes once Rostrum answers on it; SIGTERM must end it with status 0 in 5 s.
# startup  the bus goes as soon as Rostrum owns its name, while the window is still loading. Qt
#          before 6.11.3 aborts there (QTBUG-149316), so on those versions this case is skipped
#          with status 77.
set -u

B=$(realpath "${1:-build/src/app/rostrum}")
CASE=${2:-running}
QT_VERSION=${3:-0}
NAME=dev.getrostrum.Rostrum

if [ "$CASE" = startup ] &&
    [ "$(printf '%s\n' 6.11.3 "$QT_VERSION" | sort -V | head -n 1)" != 6.11.3 ]; then
    echo "skip: Qt $QT_VERSION aborts when the session bus goes during startup (QTBUG-149316, fixed in 6.11.3)"
    exit 77
fi

T=$(mktemp -d)
BUS_PID=
APP_PID=
cleanup() {
    [ -n "$APP_PID" ] && kill -9 "$APP_PID" 2>/dev/null
    [ -n "$BUS_PID" ] && kill "$BUS_PID" 2>/dev/null
    rm -rf "$T"
}
trap cleanup EXIT

export XDG_CONFIG_HOME="$T/config" XDG_STATE_HOME="$T/state" XDG_DATA_HOME="$T/data"
export PIPEWIRE_REMOTE=rostrum-test-none QT_QPA_PLATFORM=offscreen ROSTRUM_NO_GLOBAL_SHORTCUTS=1
export QT_LOGGING_RULES="rostrum.quit=true"
# Qt built with journald support (Arch, Fedora) sends messages there when stderr is not a
# terminal; keep them on stderr so a failure shows them. The checks read Rostrum's own log.
export QT_FORCE_STDERR_LOGGING=1
LOG="$XDG_STATE_HOME/rostrum/rostrum.log"
mkdir -p "$XDG_CONFIG_HOME/rostrum"
printf 'format = 1\n[general]\nwizard_done = true\nsetup_version = 2\n[updates]\ncheck = false\n' \
    >"$XDG_CONFIG_HOME/rostrum/settings.toml"
# No service directories: nothing is activated and outlives the bus.
cat >"$T/bus.conf" <<'EOF'
<busconfig>
  <type>session</type>
  <listen>unix:tmpdir=/tmp</listen>
  <auth>EXTERNAL</auth>
  <policy context="default">
    <allow send_destination="*" eavesdrop="true"/>
    <allow eavesdrop="true"/>
    <allow own="*"/>
  </policy>
</busconfig>
EOF

dbus-daemon --config-file="$T/bus.conf" --nofork --print-address=3 3>"$T/address" &
BUS_PID=$!
for _ in $(seq 50); do
    [ -s "$T/address" ] && break
    sleep 0.1
done
ADDRESS=$(head -n 1 "$T/address")
if [ -z "$ADDRESS" ] || [ "$ADDRESS" = "${DBUS_SESSION_BUS_ADDRESS:-}" ]; then
    echo "FAIL no private bus"
    exit 1
fi
export DBUS_SESSION_BUS_ADDRESS="$ADDRESS"

owned() {
    gdbus call --address "$ADDRESS" --dest org.freedesktop.DBus --object-path /org/freedesktop/DBus \
        --method org.freedesktop.DBus.NameHasOwner $NAME 2>/dev/null | grep -q true
}
answers() {
    gdbus call --address "$ADDRESS" --dest $NAME --object-path /dev/getrostrum/Rostrum/Control \
        --method dev.getrostrum.Rostrum1.ListBuses >/dev/null 2>&1
}

"$B" >"$T/rostrum.log" 2>&1 &
APP_PID=$!
ready=no
for _ in $(seq 200); do
    if [ "$CASE" = startup ]; then owned && ready=yes; else answers && ready=yes; fi
    [ $ready = yes ] && break
    kill -0 "$APP_PID" 2>/dev/null || break
    sleep 0.05
done
if [ $ready != yes ]; then
    echo "FAIL Rostrum never took its name"
    cat "$T/rostrum.log" "$LOG" 2>/dev/null
    exit 1
fi

kill "$BUS_PID"
wait "$BUS_PID" 2>/dev/null
BUS_PID=
echo "bus gone ($CASE)"
sleep 2

failures=0
if ! kill -0 "$APP_PID" 2>/dev/null; then
    wait "$APP_PID"
    echo "FAIL Rostrum ended by itself with status $? once the bus was gone"
    APP_PID=
    cat "$T/rostrum.log" "$LOG" 2>/dev/null
    exit 1
fi

kill -TERM "$APP_PID"
ended=no
for _ in $(seq 50); do
    kill -0 "$APP_PID" 2>/dev/null || { ended=yes; break; }
    sleep 0.1
done
if [ $ended = yes ]; then
    wait "$APP_PID"
    status=$?
    APP_PID=
    if [ $status -eq 0 ]; then
        echo "ok   quit with status 0 within 5 s of SIGTERM"
    else
        echo "FAIL quit with status $status"
        failures=$((failures + 1))
    fi
else
    echo "FAIL still running 5 s after SIGTERM"
    failures=$((failures + 1))
fi
if grep -q "rostrum.quit: quitting on Terminated" "$LOG" 2>/dev/null; then
    echo "ok   quit through the normal path"
else
    echo "FAIL no \"quitting on Terminated\" in $LOG"
    failures=$((failures + 1))
fi
[ $failures -eq 0 ] || cat "$T/rostrum.log" "$LOG" 2>/dev/null
exit $failures
