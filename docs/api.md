# Control API

Other programs control a running Rostrum through the `rostrum` command or the D-Bus interface
`dev.getrostrum.Rostrum1`. Use them for Stream Deck and OpenDeck keys, KDE Connect commands,
keyboard daemons and scripts. The command line covers the common controls; D-Bus adds the rest
(per-mix steps, bus lists, properties, holds, and change signals). [Stability](#stability)
says what can change between versions.

This page is the reference for both. [data/dev.getrostrum.Rostrum1.xml](../data/dev.getrostrum.Rostrum1.xml)
is the same D-Bus interface in machine-readable form. `tests/dbus-control.sh` checks that a running
Rostrum, the XML and this page list the same methods, properties and signals. Why the interface
is built this way is in [audio.md](audio.md#d-bus-and-the-command-line).

## Reaching Rostrum

| | |
| --- | --- |
| Bus | The session bus of your desktop login |
| Service | `dev.getrostrum.Rostrum`, owned by the running instance |
| Object | `/dev/getrostrum/Rostrum/Control` |
| Interface | `dev.getrostrum.Rostrum1` |

Nothing listens on the network: there is no port, no HTTP server and no remote access. Only
programs running as your user on this computer can connect to your session bus, so there is no
password or token to set up. Any such program can use every call on this page, just as it could
run `rostrum` itself.

The running instance also answers `org.freedesktop.DBus.Introspectable` and
`org.freedesktop.DBus.Properties`. A source install puts the XML in
`<prefix>/share/dbus-1/interfaces/`. With the AppImage, introspect the running instance or read
the XML in the repository.

## Command line

The `rostrum` command sends its options to the running instance over D-Bus, prints any answer and
exits.

| Option | What it does | D-Bus call |
| --- | --- | --- |
| `--scene <name>` | Switches to that scene. An exact name wins; otherwise case is ignored | `SwitchScene` |
| `--mute-mic`, `--unmute-mic`, `--toggle-mic` | The mic, as the header button. Use only one of the three | `SetMicMuted`, `ToggleMicMute` |
| `--set-volume <bus>=<level>` | Sets a fader. Repeatable. See [Bus arguments](#bus-arguments) and [Levels](#levels) | `SetBusVolume` |
| `--action <id>` | Runs an action, as if its shortcut was pressed. Repeatable. See [Actions](#actions) | `TriggerAction` |
| `--list-scenes` | Scene names, one per line, in the Scenes page order | `ListScenes` |
| `--list-actions` | `id`, tab, name, for every action | `ListActions` |
| `--list-buses` | `id`, tab, level (two decimals), tab, `muted` or `unmuted`, tab, name | `ListBuses` |
| `--no-start` | Only talk to a running Rostrum: exit with status 2 instead of starting one | |

D-Bus only (no matching flag): `StepBusVolume`, `ToggleBusInMix`, `ListBusLevels`, `ListBusChat`,
`SetBusMuted`, `ToggleBusMuted`, `SetMicFilters`, `PressAction`, `ReleaseAction`, every property
(`Connected`, `ChatMic`, `PerMixLevels`, and the rest), and the `BusLevelsChanged` /
`BusChatChanged` signals. Use `--action` for toggles that have a hotkey id (`mute_bus_<id>`,
`toggle_mic_filters`, …). `--list-buses` prints Stream levels only; Headphones, destination and
voice-chat rows need `ListBusLevels` / `ListBusChat`.

`<level>` is a number from 0 to 1, or a percentage: `game=0.8` and `game=80%` are the same. Mic gain
goes to 1.5 (`mic=150%`).

Options run in this order: `--scene`, the mic option, each `--set-volume` in the order given, each
`--action` in the order given, then the lists. The first refusal stops the rest — including when
those controls are applied at cold start (Rostrum starting with the flags), so a bad `--scene` does
not keep applying a following `--set-volume`.

`--list-buses` prints the Stream master, the Headphones master, the mic, then the playback buses of
the live scene. For a playback bus the level is its Stream level. `--list-actions` names are
translated; match on the id.

```
$ rostrum --list-buses
stream	1.00	unmuted	Stream
phones	1.00	unmuted	Headphones
mic	1.00	unmuted	Mic
game	0.80	unmuted	Game
…
```

### Exit status

| Status | Meaning |
| --- | --- |
| 0 | Done |
| 1 | Refused: a bad argument, or Rostrum said no (unknown scene, bus or action, a hold action, a level out of range). The reason is printed on stderr |
| 2 | Rostrum could not be reached: not running and `--no-start` was given, no answer within 5 seconds, or a D-Bus error that did not come from Rostrum |

### When Rostrum is not running

- The list options read the saved scenes and settings and print the same lists, without writing
  anything. `--list-buses` shows the default scene.
- A control option starts Rostrum and applies the option once the scenes are loaded. That process
  is then Rostrum: it does not exit, and a refusal (an unknown scene, say) goes to the log, not to
  stderr or the exit status. With a control option, list options print nothing.
- With `--no-start`, the command exits with status 2 and starts nothing. Deck buttons should
  always pass it, so a key press never opens Rostrum by surprise.

`rostrum --no-start` with no other option only checks whether Rostrum is running: status 0 if it
is, 2 if not. (Up to 0.4.0 it exited with status 2 either way.)

`--no-start` is in Rostrum 0.2.0 and newer.

### Options for Rostrum itself

`--autostart` marks the launch from the login autostart entry. `--restart-after` and
`--start-hidden` are passed by Restart and are hidden from `--help`. `--help`, `--version`,
`--author`, `--license` and `--desktopfile` come from KDE Frameworks. None of these is for scripts.

## D-Bus interface

### Methods

| Method | Arguments → result | What it does |
| --- | --- | --- |
| `SwitchScene` | `s name` | Switches at once. An exact name wins; otherwise case is ignored |
| `TriggerAction` | `s id` | Runs an action once. A hold action is refused with `HoldAction` |
| `PressAction` | `s id` | Starts a hold (`push_to_talk`, `push_to_mute`). Any other action runs once |
| `ReleaseAction` | `s id` | Ends a hold |
| `SetMicMuted` | `b muted` | The mic, as the header button. Clears holds that contradict it |
| `ToggleMicMute` | | Same, flipped |
| `SetBusVolume` | `s bus, d position` | Sets a level. A playback bus sets both levels; `<bus>.stream`, `<bus>.phones` or `<bus>.chat` sets one |
| `StepBusVolume` | `s bus, s mix, d delta` → `d position` | Moves a level by `delta` (−1 to 1) and returns the new level |
| `SetBusMuted` | `s bus, b muted` | Mutes a bus, the mic or a master |
| `ToggleBusMuted` | `s bus` | Same, flipped |
| `ToggleBusInMix` | `s bus, s mix` | Takes a playback bus off one mix or puts it back |
| `SetMicFilters` | `b on` | Studio Voice on or off. Saved |
| `ListScenes` | → `as` | Scene names, in the Scenes page order |
| `ListBuses` | → `a(ssdb)` | id, name, level, muted, for each fader |
| `ListBusLevels` | → `a(ssddbs)` | id, name, Stream level, Headphones level, muted, destination |
| `ListBusChat` | → `a(sbbd)` | id, voice chat set up, voice chat muted, voice chat level |
| `ListActions` | → `a(ss)` | id, name, for every action |

More on each:

- **`SetBusVolume`.** On a linked playback bus, `<bus>.stream` or `<bus>.phones` moves the other
  level by the same amount, as the linked faders do. `<bus>.chat` sets the voice chat level alone.
  The mic and the masters have one level, so a suffix on them is `InvalidValue`.
- **`StepBusVolume`.** `mix` is `stream` or `phones` to move one level of a playback bus, even when
  it is linked; `both` to move both by the same amount (returns the Stream level); or `chat` for
  the voice chat level. The mic and the masters take only `both`. Levels stop at 0 and at the top
  (1, or 1.5 for the mic). Without `PerMixLevels`, only `both` works.
- **`ToggleBusInMix`.** `mix` is `stream`, `phones` or `chat`. A bus that plays in that mix comes off
  it: Both becomes the other mix only, and a bus that was only in that mix is muted. A bus that does
  not play in it comes back. Whether the bus plays in the other mix never changes. With `chat`, the
  first call sets up the bus's voice chat (unmuted); later calls mute and unmute the sounds in voice
  chat. No app is ever moved. The mic, the masters and the bus that receives Voice are
  `InvalidValue` for `chat`.
- **`ListBuses`** has the same rows and order as `--list-buses`. The mic's and the Stream master's
  `muted` include push to mute and panic.
- **`ListBusLevels`** has one row per `ListBuses` row, in the same order. The mic and the masters
  repeat their one level and have an empty destination. A playback bus has `both`, `stream` or
  `phones`.
- **`ListBusChat`** lists the playback buses that may send to voice chat, in scene order: not the
  mic, the masters or the bus that receives Voice.
- **`ListActions`** returns the fixed actions, then `mute_bus_<id>` for each playback bus of the
  live scene and of every saved scene. A bus action whose bus is not in the live scene is refused
  with `NoSuchBus`.

### Properties

All read-only. Each change is sent as `org.freedesktop.DBus.Properties.PropertiesChanged` on the
object, carrying only the properties that changed.

| Property | Type | Meaning |
| --- | --- | --- |
| `MicMuted` | `b` | Rostrum's own mic mute: muted (and push to talk not held), push to mute held, or panic. A mute set on the mic outside Rostrum is `MicDeviceMuted` |
| `MicDeviceMuted` | `b` | The mic Rostrum captures (the chosen one, the default, or the one standing in) is muted outside Rostrum: in another mixer, or with the desktop's mic-mute key. False while no mic is captured: a missing mic is not a muted one. Not in the `ListBusLevels` rows. See [Changes made in other mixers](#changes-made-in-other-mixers) |
| `StreamMuted` | `b` | The Stream master is muted, by the user or by panic |
| `Panic` | `b` | Panic mute is on. Never saved |
| `CurrentScene` | `s` | The live scene's name |
| `Connected` | `b` | Rostrum is connected to PipeWire |
| `MicFilters` | `b` | Studio Voice is switched on. It may still be starting, or unable to run; the Studio Voice page says which |
| `PerMixLevels` | `b` | Playback buses have separate Stream and Headphones levels. False only when this system has one level per bus ([audio.md](audio.md#without-per-mix-levels)) |
| `ChatMic` | `b` | Rostrum Chat Mic is in use: some bus has voice chat set up |

### Signals

Besides `PropertiesChanged`, Rostrum sends the two bus lists when a row in them changes.

| Signal | Arguments | Sent when |
| --- | --- | --- |
| `BusLevelsChanged` | `a(ssddbs)`: the rows of `ListBusLevels` | A level, mute, destination or name changes, or the buses do (scene switch, a bus added or removed). Push to talk, push to mute and panic count: they change the mic's `muted`, and panic the Stream master's too |
| `BusChatChanged` | `a(sbbd)`: the rows of `ListBusChat` | Voice chat is set up, muted or unmuted, or its level changes, or the buses do |

- **Every row, every time.** A signal carries the whole list, not only the rows that changed. A
  client replaces what it has. A bus missing from the list is no longer in the live scene.
- **At most one every 50 ms, sent on both edges.** Leading edge: a change when no signal has gone
  out for 50 ms is sent at once, so a single key press shows without delay. Trailing edge: changes
  in the 50 ms after a signal are gathered, and when that time is up the latest state is sent, so
  the end of a fader drag is never lost. A steady stream of changes gives one signal every 50 ms.
  Each signal has its own limit.
- **Only real changes.** A list equal to the last one sent is not sent again.
- **Scene fades report the target levels.** A scene switch gives the rows the new scene's levels
  as it starts, and the fade then ramps only what you hear. Until the fade ends, `ListBusLevels`,
  `ListBusChat` and both signals report those targets, not the fading levels, and the switch sends
  one signal of each kind at most, not one per step of the fade. A client driving motor faders
  moves them straight to the targets.
- **No sender.** A signal does not say who made the change. Changes a client makes come back to it
  like any other.

To keep hardware in step, such as motor faders or key lights:

1. Subscribe to the signals first, then call `ListBusLevels` and `ListBusChat`. Apply the replies
   and the signals in the order they arrive: the later one is newer.
2. While the user holds a fader, ignore its rows. When they let go, move it to the latest row.
3. On a scene switch, move the faders to the levels in the rows at once. They are where the fade
   ends, even while it is still running.
4. Never send a position back that came from a signal.
5. When Rostrum restarts, its unique bus name changes (`NameOwnerChanged` for
   `dev.getrostrum.Rostrum`). Read the lists again.

### Changes made in other mixers

The lists, signals and properties describe Rostrum's mix. Rostrum's own devices (the masters, the
mic bus and each playback bus) follow it:

- **Their levels and mutes are Rostrum's.** If another mixer, such as pavucontrol or a desktop
  volume applet, changes one, Rostrum sets it back to the live scene's value within a second. (It
  sets a device at most once a second, so after a change of its own it waits out that second.) No
  signal is sent: the rows did not change. To change a level, use Rostrum or this interface.
- **The mic and the headphones are not Rostrum's.** Their own levels are not reported. A mute set
  on the mic Rostrum captures, in another mixer or with the desktop's mic-mute key, shows as
  `MicDeviceMuted`, never as `MicMuted` or the mic's row: nothing from that mic then reaches the
  stream, whatever `MicMuted` says. A headset that mutes itself without telling PipeWire cannot be
  seen.

A mute light or deck key that should only show live when the stream hears the mic checks both:
`MicMuted` false and `MicDeviceMuted` false.

### Errors

Only the error name is meant for programs. The message is for people, translated, and may change.

| Error | When |
| --- | --- |
| `dev.getrostrum.Rostrum1.Error.UnknownAction` | No action has that id |
| `dev.getrostrum.Rostrum1.Error.NoSuchScene` | No scene has that name, or a `scene_<n>` action has no scene at that place |
| `dev.getrostrum.Rostrum1.Error.NoSuchBus` | No bus has that id or name, or a `mute_bus_<id>` action's bus is not in the live scene |
| `dev.getrostrum.Rostrum1.Error.InvalidValue` | A level or step out of range, an unknown mix, a mix on the mic or a master, or voice chat where it cannot run |
| `dev.getrostrum.Rostrum1.Error.HoldAction` | `TriggerAction` on `push_to_talk` or `push_to_mute` |

### Holds

`PressAction` starts a hold for the caller's D-Bus connection. It lasts until that caller calls
`ReleaseAction`, or until its connection closes, so a crashed script cannot leave the mic live.
A hold therefore needs a program that stays connected while the key is down: a one-off `busctl`
or `gdbus` call ends when the command exits, and the hold with it. The command line has no hold
options; `--action push_to_talk` is refused.

### Calls never open a dialog

A script has no one to answer a dialog. With "Confirm scene switch" on, `SwitchScene` and the scene
actions still switch at once. With "Save scene changes automatically" off, unsaved level changes in
the scene being left are dropped, as the dialog's Switch button would.

## Bus arguments

Wherever a call takes a bus, it accepts:

- `stream` or `phones` for the Stream and Headphones masters. No bus can have these ids.
- `mic` for the mic.
- A playback bus id, as `ListBuses` shows it, or the bus's name. Case is ignored; ids are matched
  before names.
- For `SetBusVolume` and `--set-volume` only, a bus followed by `.stream`, `.phones` or `.chat`.
  The whole text is tried as a bus first, so a bus named `Chat.Stream` still works.

Bus ids belong to the user's scenes: `game`, `voice`, `music`, `alerts` and `desktop` exist only
until the user renames or removes those buses. Read `ListBuses` rather than assuming them.

## Levels

Levels are fader positions, the same scale the faders show: 0 is silent, 1 is the top (0 dB), and
the gain is the position cubed, so 0.5 is about −18 dB. Mic gain goes to 1.5. `SetBusVolume`
refuses a value outside the range; `StepBusVolume` clamps the result.

## Actions

`rostrum --list-actions` and `ListActions` print the current list. The ids:

| Id | What it does | Default shortcut |
| --- | --- | --- |
| `mute_mic` | Mutes or unmutes the mic | Meta+Alt+M |
| `mute_stream` | Mutes or unmutes the Stream master | Meta+Alt+S |
| `previous_scene`, `next_scene` | Loads the scene before or after the live one, in the Scenes page order | Meta+Alt+PgUp, Meta+Alt+PgDown |
| `scene_1` … `scene_8` | Loads the scene at that place in the Scenes page order | Meta+Alt+1 … Meta+Alt+4 for the first four |
| `push_to_talk` | Hold: the mic is live while held | |
| `push_to_mute` | Hold: the mic is muted while held | |
| `panic_mute` | Mutes the mic and the Stream master; again brings both back as they were | |
| `toggle_sidetone` | Sidetone on or off | |
| `mute_headphones` | Mutes or unmutes the Headphones master | |
| `stream_volume_up`, `stream_volume_down` | Moves the Stream master by 5 % | |
| `toggle_mic_filters` | Studio Voice on or off | |
| `mic_check` | Starts a mic check, or stops the one running | |
| `mute_bus_<id>` | Mutes or unmutes one playback bus | |

Action ids are also the keys in `settings.toml` `[hotkeys]` and the names registered with the
desktop's shortcut service, so they do not change.

## Examples

The command line:

```sh
rostrum --no-start --toggle-mic
rostrum --no-start --scene "Just Chatting"
rostrum --no-start --action panic_mute
rostrum --no-start --set-volume music=40% --set-volume game.phones=0.6
rostrum --list-buses
```

`busctl` (systemd). Put `--` before the arguments when a number can be negative:

```sh
busctl --user call dev.getrostrum.Rostrum /dev/getrostrum/Rostrum/Control \
  dev.getrostrum.Rostrum1 ToggleMicMute
busctl --user call -- dev.getrostrum.Rostrum /dev/getrostrum/Rostrum/Control \
  dev.getrostrum.Rostrum1 StepBusVolume ssd game stream -0.05
busctl --user get-property dev.getrostrum.Rostrum /dev/getrostrum/Rostrum/Control \
  dev.getrostrum.Rostrum1 MicMuted CurrentScene
busctl --user introspect dev.getrostrum.Rostrum /dev/getrostrum/Rostrum/Control \
  dev.getrostrum.Rostrum1
```

`gdbus` (GLib). Again, `--` before negative numbers:

```sh
gdbus call --session --dest dev.getrostrum.Rostrum --object-path /dev/getrostrum/Rostrum/Control \
  --method dev.getrostrum.Rostrum1.SetBusVolume music.stream 0.5
gdbus call --session --dest dev.getrostrum.Rostrum --object-path /dev/getrostrum/Rostrum/Control \
  --method dev.getrostrum.Rostrum1.StepBusVolume -- game both -0.1
gdbus call --session --dest dev.getrostrum.Rostrum --object-path /dev/getrostrum/Rostrum/Control \
  --method org.freedesktop.DBus.Properties.GetAll dev.getrostrum.Rostrum1
# Follow changes: prints PropertiesChanged, BusLevelsChanged and BusChatChanged as they come
gdbus monitor --session --dest dev.getrostrum.Rostrum --object-path /dev/getrostrum/Rostrum/Control
```

Only the levels, with `busctl`:

```sh
busctl --user monitor \
  --match "type='signal',sender='dev.getrostrum.Rostrum',interface='dev.getrostrum.Rostrum1',member='BusLevelsChanged'"
```

A call that Rostrum refuses fails with the error name and a message, for example
`GDBus.Error:dev.getrostrum.Rostrum1.Error.NoSuchScene: There is no scene called “Nowhere”.`

## The OpenDeck plugin

The plugin in `tools/opendeck/` is a client of this interface ([README](../README.md#opendeck)).

- It keeps its own session bus connection, follows `PropertiesChanged`, `BusLevelsChanged` and
  `BusChatChanged`, and reads `ListScenes` every second to draw the keys. It introspects the
  object once per Rostrum instance; when the change signals are missing, it reads the bus lists
  every second as well. Push to talk uses `PressAction` and `ReleaseAction` on that connection, so
  a hold ends if the plugin stops.
- When it cannot connect, it runs `rostrum --no-start …` instead and tries D-Bus again every 5
  seconds. The command line reports no live state, so in that mode Push to talk, the volume keys
  and keys set to one side show Unavailable, and Panic mute, Switch scene and Studio Voice show
  plain titles. It never starts Rostrum.
- Rostrum versions without `--no-start` (0.1.0) get no command line fallback.

## Versions

Rostrum 0.1.0 had every method and property above except these:

| Added or changed | In |
| --- | --- |
| `--no-start` | 0.2.0 |
| `<bus>.stream` and `<bus>.phones` in `SetBusVolume` and `--set-volume` | 0.4.0 |
| `StepBusVolume`, `ToggleBusInMix`, `ListBusLevels`, `PerMixLevels` | 0.5.0 |
| `ListBusChat`, `ChatMic`, `<bus>.chat` | 0.5.0 |
| `BusLevelsChanged`, `BusChatChanged` signals | 0.5.0 |
| `rostrum --no-start` alone exits 0 when Rostrum is running | 0.5.0 |
| `MicDeviceMuted` | 0.5.0 |

A client that needs a newer member can introspect the object first, or treat
`org.freedesktop.DBus.Error.UnknownMethod` as "not on this version".

## Stability

`dev.getrostrum.Rostrum1` only grows. Once a method, property, signal or error has shipped in a
tagged release, it keeps its name, arguments and meaning. New ones may be added. A change that would
break a caller ships as a new interface, `dev.getrostrum.Rostrum2`, and `Rostrum1` keeps working
beside it for at least one minor release after that.

The command line follows the same rule for what has been released: its options, exit statuses and
the columns of the list options stay as they are. New options may be added, and new list columns
only at the end of a line.

Anything marked "next release" under [Versions](#versions) is on `main` but not yet in a release.
It may still change until it ships.

Not covered: text meant for people, such as action names and error messages, which is translated
and may change; the order of `ListActions`; and anything this page does not describe.
