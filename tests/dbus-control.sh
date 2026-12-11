#!/bin/sh
# Drives the D-Bus control interface and the command line of a Rostrum started on a private
# session bus, offscreen, with no PipeWire, no update check and a throwaway config. It never
# reaches the desktop's own session bus or a Rostrum already running there.
#
#   tests/dbus-control.sh build/src/app/rostrum
set -u

if [ "${1:-}" != "--inside" ]; then
    B=$(realpath "${1:-build/src/app/rostrum}")
    T=$(mktemp -d)
    trap 'rm -rf "$T"' EXIT
    export XDG_CONFIG_HOME="$T/config" XDG_STATE_HOME="$T/state" XDG_DATA_HOME="$T/data"
    export PIPEWIRE_REMOTE=rostrum-test-none QT_QPA_PLATFORM=offscreen ROSTRUM_NO_GLOBAL_SHORTCUTS=1
    mkdir -p "$XDG_CONFIG_HOME/rostrum"
    printf 'format = 1\n[general]\nwizard_done = true\nsetup_version = 2\n[updates]\ncheck = false\n' \
        >"$XDG_CONFIG_HOME/rostrum/settings.toml"
    # No service directories: nothing (portal, KWallet, accessibility bus) is activated and outlives the bus.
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
    dbus-run-session --config-file="$T/bus.conf" -- sh "$0" --inside "$B"
    exit $?
fi

B=$2
DEST=dev.getrostrum.Rostrum
OBJ=/dev/getrostrum/Rostrum/Control
IFACE=dev.getrostrum.Rostrum1
failures=0

check() { # description, expected, actual
    if [ "$2" = "$3" ]; then
        echo "ok   $1"
    else
        echo "FAIL $1: expected [$2], got [$3]"
        failures=$((failures + 1))
    fi
}
status() { "$@" >/dev/null 2>&1; echo $?; }
prop() { gdbus call --session --dest $DEST --object-path $OBJ --method org.freedesktop.DBus.Properties.Get $IFACE "$1"; }
call() { m=$1; shift; gdbus call --session --dest $DEST --object-path $OBJ --method "$IFACE.$m" "$@" 2>&1; }
level() { call ListBusLevels | grep -oE "\('$1'[^)]*\)"; }
err() { "$@" 2>&1 | grep -o 'GDBus.Error:[A-Za-z0-9.]*'; }

# Guarded deck commands must exit without starting an instance, even without a display.
check "no-start absent control" "2" "$(status env -u DISPLAY -u WAYLAND_DISPLAY -u QT_QPA_PLATFORM "$B" --no-start --toggle-mic)"
check "no-start absent query" "2" "$(status "$B" --no-start --list-buses)"
check "no-start alone" "2" "$(status "$B" --no-start)"
check "no-start writes nothing" "no" "$([ -d "$XDG_CONFIG_HOME/rostrum/scenes" ] && echo yes || echo no)"

# Without a running Rostrum, lists come from disk and nothing is written.
check "offline scene list" "Live" "$("$B" --list-scenes)"
check "offline query writes nothing" "no" "$([ -d "$XDG_CONFIG_HOME/rostrum/scenes" ] && echo yes || echo no)"
check "version needs no display" "0" "$(status env -u DISPLAY -u WAYLAND_DISPLAY -u QT_QPA_PLATFORM "$B" --version)"
check "bad volume argument" "1" "$(status "$B" --set-volume game)"

"$B" >/dev/null 2>&1 &
PID=$!
i=0
until gdbus call --session --dest org.freedesktop.DBus --object-path /org/freedesktop/DBus \
    --method org.freedesktop.DBus.NameHasOwner $DEST 2>/dev/null | grep -q true; do
    i=$((i + 1))
    if [ $i -gt 100 ]; then
        echo "FAIL Rostrum did not take its D-Bus name"
        kill $PID 2>/dev/null
        exit 1
    fi
    sleep 0.1
done
sleep 0.5

check "scene list" "Live" "$("$B" --list-scenes)"
check "bus list" "game	1.00	unmuted	Game" "$("$B" --list-buses | grep '^game')"
gdbus monitor --session --dest $DEST --object-path $OBJ >"$XDG_STATE_HOME/monitor.txt" 2>&1 &
MON=$!
sleep 0.3
check "mute mic" "0" "$(status "$B" --mute-mic)"
sleep 0.3
kill $MON
check "PropertiesChanged sent" "1" \
    "$(grep -c "PropertiesChanged ('$IFACE', {'MicMuted': <true>" "$XDG_STATE_HOME/monitor.txt")"

# A row change sends the whole list. The latest rows always arrive, and rows equal to the last
# ones sent are not sent again.
sent() { grep "\.$1 " "$XDG_STATE_HOME/signals.txt" | tail -n 1 | sed "s/.*\.$1 //"; }
gdbus monitor --session --dest $DEST --object-path $OBJ >"$XDG_STATE_HOME/signals.txt" 2>&1 &
MON=$!
sleep 0.3
call SetBusVolume game 0.25 >/dev/null
call SetBusMuted game true >/dev/null
sleep 0.3
check "BusLevelsChanged has the new row" "('game', 'Game', 0.25, 0.25, true, 'both')" \
    "$(sent BusLevelsChanged | grep -oE "\('game'[^)]*\)")"
check "the last BusLevelsChanged is ListBusLevels" "$(call ListBusLevels)" "$(sent BusLevelsChanged)"
count=$(grep -c '\.BusLevelsChanged ' "$XDG_STATE_HOME/signals.txt")
call SetMicFilters true >/dev/null
call SetMicFilters false >/dev/null
sleep 0.3
check "a property change is published" "yes" \
    "$(grep -q "PropertiesChanged ('$IFACE', {'MicFilters'" "$XDG_STATE_HOME/signals.txt" && echo yes)"
check "unchanged rows are not sent" "$count" "$(grep -c '\.BusLevelsChanged ' "$XDG_STATE_HOME/signals.txt")"
call SetBusMuted game false >/dev/null
call SetBusVolume game 1.0 >/dev/null
sleep 0.3
kill $MON
check "BusLevelsChanged after undoing" "('game', 'Game', 1.0, 1.0, false, 'both')" \
    "$(sent BusLevelsChanged | grep -oE "\('game'[^)]*\)")"
check "MicMuted property" "(<true>,)" "$(prop MicMuted)"
check "toggle mic with no-start" "0" "$(status env -u DISPLAY -u WAYLAND_DISPLAY -u QT_QPA_PLATFORM "$B" --no-start --toggle-mic)"
check "MicMuted after toggle" "(<false>,)" "$(prop MicMuted)"
# MicDeviceMuted is the captured mic's own mute, set outside Rostrum. Without PipeWire there is no
# mic. Rostrum's own mute never sets it, it is in GetAll, and nothing can set it over D-Bus.
check "MicDeviceMuted without a mic" "(<false>,)" "$(prop MicDeviceMuted)"
call SetMicMuted true >/dev/null
check "Rostrum's mute is not the device's" "(<false>,)" "$(prop MicDeviceMuted)"
call SetMicMuted false >/dev/null
check "MicDeviceMuted in GetAll" "1" "$(gdbus call --session --dest $DEST --object-path $OBJ \
    --method org.freedesktop.DBus.Properties.GetAll $IFACE | grep -c "'MicDeviceMuted': <false>")"
# Without PipeWire the engine is not Connected; GetAll still exposes every property.
check "Connected without PipeWire" "(<false>,)" "$(prop Connected)"
getall=$(gdbus call --session --dest $DEST --object-path $OBJ \
    --method org.freedesktop.DBus.Properties.GetAll $IFACE)
prop_count=$(printf '%s\n' "$getall" | grep -oE "'[A-Za-z]+': <" | wc -l)
check "GetAll has 9 properties" "9" "$prop_count"
for p in MicMuted MicDeviceMuted StreamMuted Panic CurrentScene Connected MicFilters PerMixLevels ChatMic; do
    check "GetAll has $p" "1" "$(printf '%s\n' "$getall" | grep -c "'$p': <")"
done
setprop() { gdbus call --session --dest $DEST --object-path $OBJ --method org.freedesktop.DBus.Properties.Set \
    $IFACE "$1" "$2" 2>&1; }
check "MicDeviceMuted is read-only" "GDBus.Error:org.freedesktop.DBus.Error.PropertyReadOnly" \
    "$(err setprop MicDeviceMuted '<true>')"
check "MicDeviceMuted not added to the rows" "6" "$(level mic | awk -F, '{print NF}')"
# On its own, --no-start asks whether Rostrum is running.
check "no-start alone while running" "0" "$(status env -u DISPLAY -u WAYLAND_DISPLAY -u QT_QPA_PLATFORM "$B" --no-start)"
check "unknown scene" "1" "$(status "$B" --scene Nowhere)"
check "known scene" "0" "$(status "$B" --scene live)"
check "CurrentScene after --scene" "(<'Live'>,)" "$(prop CurrentScene)"
check "set volume by name" "0" "$(status "$B" --set-volume Game=50%)"
check "volume applied" "game	0.50	unmuted	Game" "$("$B" --list-buses | grep '^game')"
# One level; Game is linked, so its Stream level (the listed one) moves by the same amount.
check "set headphones level" "0" "$(status "$B" --set-volume game.phones=40%)"
check "linked stream level follows" "game	0.40	unmuted	Game" "$("$B" --list-buses | grep '^game')"
check "set both levels" "0" "$(status "$B" --set-volume game=0.8)"
check "both levels applied" "game	0.80	unmuted	Game" "$("$B" --list-buses | grep '^game')"
check "mic has one level" "1" "$(status "$B" --set-volume mic.phones=0.5)"
check "back to half" "0" "$(status "$B" --set-volume game=50%)"
check "volume out of range" "1" "$(status "$B" --set-volume game=2)"
check "mic gain to 150 %" "0" "$(status "$B" --set-volume mic=1.5)"
check "unknown bus" "1" "$(status "$B" --set-volume nowhere=0.5)"
check "unknown action" "1" "$(status "$B" --action launch_rockets)"
check "hold action refused" "1" "$(status "$B" --action push_to_talk)"
check "bus mute action" "0" "$(status "$B" --action mute_bus_game)"
check "bus muted" "game	0.50	muted	Game" "$("$B" --list-buses | grep '^game')"
check "ToggleBusMuted unmutes" "0" "$(status call ToggleBusMuted game)"
check "bus unmuted via ToggleBusMuted" "game	0.50	unmuted	Game" "$("$B" --list-buses | grep '^game')"
check "ToggleBusMuted mutes again" "0" "$(status call ToggleBusMuted game)"
check "bus muted via ToggleBusMuted" "game	0.50	muted	Game" "$("$B" --list-buses | grep '^game')"
call ToggleBusMuted game >/dev/null
check "action list has bus actions" "mute_bus_game	Mute Game bus" "$("$B" --list-actions | grep '^mute_bus_game')"
check "panic" "0" "$(status "$B" --action panic_mute)"
check "Panic property" "(<true>,)" "$(prop Panic)"
check "StreamMuted during panic" "(<true>,)" "$(prop StreamMuted)"
check "panic off" "0" "$(status "$B" --action panic_mute)"
check "StreamMuted after panic" "(<false>,)" "$(prop StreamMuted)"
check "masters by reserved id" "0" "$(status gdbus call --session --dest $DEST --object-path $OBJ --method $IFACE.SetBusMuted stream true)"
check "StreamMuted property" "(<true>,)" "$(prop StreamMuted)"
gdbus call --session --dest $DEST --object-path $OBJ --method $IFACE.SetBusMuted stream false >/dev/null
check "MicFilters off by default" "(<false>,)" "$(prop MicFilters)"
check "mic filters on" "0" "$(status gdbus call --session --dest $DEST --object-path $OBJ --method $IFACE.SetMicFilters true)"
check "MicFilters property" "(<true>,)" "$(prop MicFilters)"
check "mic filter action" "0" "$(status "$B" --action toggle_mic_filters)"
check "MicFilters after toggle" "(<false>,)" "$(prop MicFilters)"
"$B" --action toggle_mic_filters
sleep 0.8
check "mic filters saved" "1" "$(sed -n '/^\[mic_filters\]/,/^\[/p' "$XDG_CONFIG_HOME/rostrum/settings.toml" | grep -c '^enabled = true')"

# Deck keys: step one mix, read both levels, take a bus off one side.
"$B" --set-volume game=50%
call SetBusMuted game true >/dev/null
call SetBusMuted stream false >/dev/null
call SetBusVolume stream 1.0 >/dev/null
"$B" --set-volume mic=1.5
check "PerMixLevels without PipeWire" "(<true>,)" "$(prop PerMixLevels)"
check "bus levels" "('game', 'Game', 0.5, 0.5, true, 'both')" "$(level game)"
check "master levels" "('stream', 'Stream', 1.0, 1.0, false, '')" "$(level stream)"
check "step one mix" "(0.75,)" "$(call StepBusVolume game stream 0.25)"
check "linked headphones stay" "('game', 'Game', 0.75, 0.5, true, 'both')" "$(level game)"
check "step both keeps the gap" "(1.0,)" "$(call StepBusVolume game both 0.25)"
check "gap kept" "('game', 'Game', 1.0, 0.75, true, 'both')" "$(level game)"
check "both stops at the top" "('game', 'Game', 1.0, 0.75, true, 'both')" "$(call StepBusVolume game both 0.1 >/dev/null; level game)"
check "mic stays at 150 %" "(1.5,)" "$(call StepBusVolume mic both 0.5)"
check "step on the mic's mix" "GDBus.Error:dev.getrostrum.Rostrum1.Error.InvalidValue" "$(err call StepBusVolume mic stream 0.1)"
check "step with an unknown mix" "GDBus.Error:dev.getrostrum.Rostrum1.Error.InvalidValue" "$(err call StepBusVolume game sideways 0.1)"
check "step too large" "GDBus.Error:dev.getrostrum.Rostrum1.Error.InvalidValue" "$(err call StepBusVolume game both 1.5)"
check "step on an unknown bus" "GDBus.Error:dev.getrostrum.Rostrum1.Error.NoSuchBus" "$(err call StepBusVolume nowhere both 0.1)"
"$B" --set-volume game=50%
call ToggleBusInMix game phones >/dev/null
check "on for me from muted" "('game', 'Game', 0.5, 0.5, false, 'phones')" "$(level game)"
call ToggleBusInMix game stream >/dev/null
check "back on stream" "('game', 'Game', 0.5, 0.5, false, 'both')" "$(level game)"
call ToggleBusInMix game stream >/dev/null
check "off stream" "('game', 'Game', 0.5, 0.5, false, 'phones')" "$(level game)"
call ToggleBusInMix game stream >/dev/null
check "in-mix toggle on a master" "GDBus.Error:dev.getrostrum.Rostrum1.Error.InvalidValue" "$(err call ToggleBusInMix stream stream)"
check "in-mix toggle needs one mix" "GDBus.Error:dev.getrostrum.Rostrum1.Error.InvalidValue" "$(err call ToggleBusInMix game both)"

# Voice chat: the interface lists it, the first press sets it up, the next ones switch it off and on.
chatrow() { call ListBusChat | grep -oE "\('$1'[^)]*\)"; }
check "ChatMic property" "(<false>,)" "$(prop ChatMic)"
check "ListBusChat row" "('game', false, false, 0.69999999999999996)" "$(chatrow game)"
check "ListBusChat has no mic" "" "$(chatrow mic)"
check "ListBusChat has no master" "" "$(chatrow stream)"
gdbus monitor --session --dest $DEST --object-path $OBJ >"$XDG_STATE_HOME/signals.txt" 2>&1 &
MON=$!
sleep 0.3
# The in-mix toggles above may still have a BusLevelsChanged on its way. A change of our own is
# sent with or after it, so once ours has arrived, any later one comes from the chat press.
call SetBusVolume music 0.75 >/dev/null
for _ in $(seq 40); do grep -q "('music', 'Music', 0.75," "$XDG_STATE_HOME/signals.txt" && break; sleep 0.05; done
mark=$(wc -l <"$XDG_STATE_HOME/signals.txt")
call ToggleBusInMix game chat >/dev/null
sleep 0.3
kill $MON
check "first chat press sets it up" "('game', true, false, 0.69999999999999996)" "$(chatrow game)"
check "BusChatChanged has the new row" "('game', true, false, 0.69999999999999996)" \
    "$(sent BusChatChanged | grep -oE "\('game'[^)]*\)")"
check "the last BusChatChanged is ListBusChat" "$(call ListBusChat)" "$(sent BusChatChanged)"
check "chat leaves BusLevelsChanged alone" "0" \
    "$(tail -n +$((mark + 1)) "$XDG_STATE_HOME/signals.txt" | grep -c '\.BusLevelsChanged ')"
call SetBusVolume music 1.0 >/dev/null
call ToggleBusInMix game chat >/dev/null
check "next press switches it off" "('game', true, true, 0.69999999999999996)" "$(chatrow game)"
call ToggleBusInMix game chat >/dev/null
check "and on again" "('game', true, false, 0.69999999999999996)" "$(chatrow game)"
check "chat toggle leaves the destination" "('game', 'Game', 0.5, 0.5, false, 'both')" "$(level game)"
call SetBusVolume game.chat 0.5 >/dev/null
check "chat level set" "('game', true, false, 0.5)" "$(chatrow game)"
check "chat level step" "(0.75,)" "$(call StepBusVolume game chat 0.25)"
check "chat step leaves the mixes" "('game', 'Game', 0.5, 0.5, false, 'both')" "$(level game)"
check "chat on the voice bus" "GDBus.Error:dev.getrostrum.Rostrum1.Error.InvalidValue" "$(err call ToggleBusInMix voice chat)"
check "chat on the mic" "GDBus.Error:dev.getrostrum.Rostrum1.Error.InvalidValue" "$(err call ToggleBusInMix mic chat)"
check "chat level on the voice bus" "GDBus.Error:dev.getrostrum.Rostrum1.Error.InvalidValue" "$(err call SetBusVolume voice.chat 0.5)"
"$B" --set-volume game.chat=30%
check "cli chat level" "('game', true, false, 0.29999999999999999)" "$(chatrow game)"

# Exercise the plugin adapter against this private running instance, including its safe CLI
# fallback. No physical deck, live session bus or mixer graph is involved.
if command -v python3 >/dev/null 2>&1; then
    python3 -B - "$B" "$(dirname "$0")/../tools/opendeck/dev.getrostrum.Rostrum.sdPlugin/plugin.py" <<'PYPLUGIN'
import asyncio
import importlib.util
import subprocess
import sys
spec = importlib.util.spec_from_file_location('rostrum_plugin', sys.argv[2])
plugin = importlib.util.module_from_spec(spec)
spec.loader.exec_module(plugin)

async def exercise(controls, observe):
    await controls.ensure_bus()
    buses, scenes = await controls.snapshot()
    assert 'Live' in scenes and 'mic' in buses, (scenes, list(buses))
    if not controls.cli_only:
        for key in ('MicMuted', 'Panic', 'CurrentScene', 'MicFilters'):
            assert key in controls.props, controls.props
    await controls.scene('Live')
    for bus in ('mic', 'game', 'stream', 'phones'):
        before = (await observe.snapshot(fresh=True))[0][bus]['muted']
        await controls.toggle(bus)
        assert (await observe.snapshot(fresh=True))[0][bus]['muted'] != before, bus
        await controls.toggle(bus)
    await controls.panic()
    assert (await observe.snapshot(fresh=True))[0]['stream']['muted']
    await controls.panic()

async def properties_follow_signals(controls):
    # MicMuted must change through PropertiesChanged decoded from real bytes, not a new GetAll.
    gets = []
    original = controls.bus.call
    async def counting(destination, path, interface, member, *args, **kwargs):
        if member == 'GetAll':
            gets.append(member)
        return await original(destination, path, interface, member, *args, **kwargs)
    controls.bus.call = counting
    before = controls.props['MicMuted']
    await controls.toggle('mic')
    for _ in range(20):
        if controls.props.get('MicMuted') != before:
            break
        await asyncio.sleep(0.05)
    assert controls.props.get('MicMuted') is (not before), controls.props
    assert not gets, gets
    await controls.toggle('mic')
    controls.bus.call = original

async def rows_follow_signals(controls):
    # Levels and chat set by another client must arrive as BusLevelsChanged and BusChatChanged
    # decoded from real bytes, with no list call.
    assert controls.signals is True, controls.signals
    lists = []
    original = controls.bus.call
    async def counting(destination, path, interface, member, *args, **kwargs):
        if member.startswith('List'):
            lists.append(member)
        return await original(destination, path, interface, member, *args, **kwargs)
    controls.bus.call = counting
    async def follows(option, value, row):
        await asyncio.to_thread(subprocess.run, [sys.argv[1], option, value], check=True)
        for _ in range(40):
            if row(controls.bus_map()):
                return
            await asyncio.sleep(0.025)
        raise AssertionError((option, value, controls.bus_map()))
    await follows('--set-volume', 'game.stream=20%', lambda buses: abs(buses['game']['stream'] - 0.2) < 1e-9)
    await follows('--set-volume', 'game.chat=40%', lambda buses: abs(buses['game']['chat']['level'] - 0.4) < 1e-9)
    await follows('--action', 'mute_bus_game', lambda buses: buses['game']['muted'])
    await follows('--action', 'mute_bus_game', lambda buses: not buses['game']['muted'])
    assert not lists, lists
    controls.bus.call = original

async def hold_and_release(controls):
    if not (await controls.snapshot(fresh=True))[0]['mic']['muted']:
        await controls.toggle('mic')
    await controls.press('push_to_talk')
    await asyncio.sleep(0.5)
    assert controls.props['MicMuted'] is False, controls.props
    assert not (await controls.snapshot(fresh=True))[0]['mic']['muted']
    await controls.release('push_to_talk')
    await asyncio.sleep(0.1)
    assert controls.props['MicMuted'] is True, controls.props

async def mix_controls(controls):
    buses, _ = await controls.snapshot(fresh=True)
    assert controls.levels is True, controls.levels
    start = buses['game']
    level = await controls.step('game', 'stream', -0.1)
    game = (await controls.snapshot(fresh=True))[0]['game']
    assert abs(level - max(0.0, start['stream'] - 0.1)) < 1e-9, (level, start)
    assert abs(game['stream'] - level) < 1e-9 and game['phones'] == start['phones'], game
    await controls.toggle_in_mix('game', 'stream')
    toggled = (await controls.snapshot(fresh=True))[0]['game']
    await controls.toggle_in_mix('game', 'stream')
    assert toggled['destination'] != game['destination'], (game, toggled)
    assert (await controls.snapshot(fresh=True))[0]['game']['destination'] == game['destination']

async def main():
    direct = plugin.Controls(executable=sys.argv[1])
    await direct.ensure_bus()
    assert direct.owner and direct.owner.startswith(':'), (direct.owner, direct.cli_only)
    assert not direct.cli_only
    await exercise(direct, direct)
    await properties_follow_signals(direct)
    await rows_follow_signals(direct)
    await hold_and_release(direct)
    await mix_controls(direct)

    async def fail_bus(address=None):
        raise OSError('no session bus')

    fallback = plugin.Controls(executable=sys.argv[1], bus_factory=fail_bus)
    await exercise(fallback, direct)
    await fallback.close()
    await direct.close()
    print('ok   OpenDeck D-Bus and CLI adapters')

asyncio.run(main())
PYPLUGIN
    check "OpenDeck adapters" "0" "$?"
fi

# A one-shot gdbus PressAction ends when the client leaves; the mic must not stay live.
"$B" --mute-mic
gdbus call --session --dest $DEST --object-path $OBJ --method $IFACE.PressAction push_to_talk >/dev/null
sleep 0.5
check "hold released when the client left" "(<true>,)" "$(prop MicMuted)"
# TriggerAction on a hold must name HoldAction.
check "TriggerAction hold error name" "GDBus.Error:dev.getrostrum.Rostrum1.Error.HoldAction" \
    "$(err call TriggerAction push_to_talk)"
# ReleaseAction on a kept connection ends the hold without disconnecting.
if command -v python3 >/dev/null 2>&1; then
    "$B" --mute-mic
    python3 -B - "$(dirname "$0")/../tools/opendeck/dev.getrostrum.Rostrum.sdPlugin/plugin.py" <<'PYRELEASE'
import asyncio
import importlib.util
import sys
spec = importlib.util.spec_from_file_location('rostrum_plugin', sys.argv[1])
plugin = importlib.util.module_from_spec(spec)
spec.loader.exec_module(plugin)

async def mic_muted(controls):
    buses = (await controls.snapshot(fresh=True))[0]
    return buses['mic']['muted']

async def main():
    controls = plugin.Controls()
    await controls.ensure_bus()
    await controls.press('push_to_talk')
    assert await mic_muted(controls) is False
    await controls.release('push_to_talk')
    assert await mic_muted(controls) is True
    await controls.close()

asyncio.run(main())
PYRELEASE
    check "ReleaseAction ends hold on a kept connection" "0" "$?"
fi

# The OpenDeck plugin holds push to talk on its own connection: live while it runs, released
# by Rostrum when the plugin dies, even by SIGKILL with no chance to call ReleaseAction.
if command -v python3 >/dev/null 2>&1; then
    "$B" --mute-mic
    marker="$XDG_STATE_HOME/opendeck-hold"
    rm -f "$marker"
    python3 -B - "$(dirname "$0")/../tools/opendeck/dev.getrostrum.Rostrum.sdPlugin/plugin.py" "$marker" <<'PYHOLD' &
import asyncio
import importlib.util
import sys
spec = importlib.util.spec_from_file_location('rostrum_plugin', sys.argv[1])
plugin = importlib.util.module_from_spec(spec)
spec.loader.exec_module(plugin)

async def main():
    controls = plugin.Controls()
    await controls.ensure_bus()
    await controls.press('push_to_talk')
    open(sys.argv[2], 'w').close()
    await asyncio.sleep(60)

asyncio.run(main())
PYHOLD
    HOLD=$!
    i=0
    while [ ! -e "$marker" ] && [ $i -lt 50 ]; do sleep 0.1; i=$((i + 1)); done
    sleep 0.5
    check "plugin hold still live after 0.5 s" "(<false>,)" "$(prop MicMuted)"
    kill -KILL $HOLD
    wait $HOLD 2>/dev/null
    sleep 0.5
    check "plugin hold released when the plugin was killed" "(<true>,)" "$(prop MicMuted)"
fi
check "error name" "GDBus.Error:dev.getrostrum.Rostrum1.Error.NoSuchScene" \
    "$(gdbus call --session --dest $DEST --object-path $OBJ --method $IFACE.SwitchScene Nowhere 2>&1 | grep -o 'GDBus.Error:[A-Za-z0-9.]*')"

XML="$(dirname "$0")/../data/$IFACE.xml"
API_DOC="$(dirname "$0")/../docs/api.md"
introspected=$(gdbus introspect --session --dest $DEST --object-path $OBJ | sed -n "/interface $IFACE/,/};/p")
# gdbus lists methods and signals the same way, each under its own heading.
members() { printf '%s\n' "$introspected" | sed -n "/^ *$1:\$/,/^ *[a-z]*:\$/p" | grep -oE '^ +[A-Z][A-Za-z]+\(' | tr -d ' (' | sort | tr '\n' ' '; }
methods=$(members methods)
documented=$(grep -oE '<method name="[A-Za-z]+"' "$XML" | sed 's/.*name="//; s/"//' | sort | tr '\n' ' ')
check "introspection matches the XML" "$documented" "$methods"
signals=$(members signals)
documented=$(grep -oE '<signal name="[A-Za-z]+"' "$XML" | sed 's/.*name="//; s/"//' | sort | tr '\n' ' ')
check "introspected signals match the XML" "$documented" "$signals"
properties=$(printf '%s\n' "$introspected" | grep -oE '^ +readonly [^ ]+ [A-Za-z]+' | awk '{print $3}' | sort | tr '\n' ' ')
documented=$(grep -oE '<property name="[A-Za-z]+"' "$XML" | sed 's/.*name="//; s/"//' | sort | tr '\n' ' ')
check "introspected properties match the XML" "$documented" "$properties"
# docs/api.md is the reference for people: every member of the XML has its own row there.
missing=""
for member in $(grep -oE '<(method|property|signal) name="[A-Za-z]+"' "$XML" | sed 's/.*name="//; s/"//'); do
    grep -qE "^\| \`$member\` \|" "$API_DOC" || missing="$missing $member"
done
check "every member has a row in docs/api.md" "" "$missing"

kill $PID
wait $PID 2>/dev/null
check "holds and panic never saved" "" "$(grep -rilE 'panic|push_to_talk_held|hold' "$XDG_CONFIG_HOME/rostrum/scenes" 2>/dev/null)"

[ $failures -eq 0 ] && echo "all D-Bus checks passed"
exit $failures
