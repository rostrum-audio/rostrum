<h1 align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/brand/lockup-on-dark.svg">
    <img alt="Rostrum" src="docs/brand/lockup.svg" height="72">
  </picture>
</h1>

<p align="center">
  <a href="https://github.com/rostrum-audio/rostrum/actions/workflows/ci.yml"><img alt="CI" src="https://github.com/rostrum-audio/rostrum/actions/workflows/ci.yml/badge.svg"></a>
  <a href="LICENSE"><img alt="License: Apache-2.0" src="https://img.shields.io/badge/license-Apache--2.0-blue"></a>
  <img alt="Platform: Linux" src="https://img.shields.io/badge/platform-Linux-FFB43C">
  <img alt="Audio: PipeWire" src="https://img.shields.io/badge/audio-PipeWire-22D3B6">
  <img alt="UI: Qt 6 and Kirigami" src="https://img.shields.io/badge/UI-Qt%206%20%2B%20Kirigami-7B61FF">
  <a href="https://getrostrum.dev"><img alt="Website: getrostrum.dev" src="https://img.shields.io/badge/web-getrostrum.dev-FF4F5E"></a>
  <a href="https://www.opensourcealternatives.to"><img src="https://www.opensourcealternatives.to/badge-osa.svg" alt="As seen on Open Source Alternatives"></a>
</p>

> *A stream mix console for Linux, not a patchbay.*

![The Mixer: Headphones and Stream masters, then six buses with Headphones and Stream faders (linked), mute, solo, destinations and the apps on each bus, and FX for Studio Voice](docs/screenshots/mixer.png)


## 🌟 Highlights

- 🎚️ **Buses, not wires.** Game, Voice, Mic, Music, Alerts and Desktop each get mute, and every
  playback bus gets solo plus a Headphones fader and a Stream fader, linked so they move together
  until you unlink them.
- 🎧 **Two mixes from one console.** Send each bus to your headphones, to the stream, or to both.
  Music can play for viewers without playing in your ears.
- 🔴 **OBS in one click.** OBS captures `Rostrum Stream Mix` and `Rostrum Mic` separately.
  Preview the setup changes, including muting duplicate captures, and undo applied changes.
  Other application or headphone captures can bypass Rostrum’s bus exclusions.
- 🎙️ **Studio Voice.** Optional local mic processing: RNNoise reduces background noise, with a
  rumble filter, gate, tone EQ, de-esser, compressor and limiter, and three sounds to start from
  (Natural, Studio, Noisy desk). Apply it to the stream and eligible recording apps, or only the
  stream; audio tools stay plain by default and per-app choices are available. Processing runs
  inside PipeWire, including after Rostrum quits.
- 👂 **Check your stream mic.** Check Mic records 5 seconds of your Rostrum Mic signal, gain and
  filters included, plays it back in your headphones only, and tells you if the level is good, too
  quiet or too loud. This checks the mic path before OBS, not the audience’s final audio.
- ✅ **Check stream readiness.** Inspect effective controls, devices, channel links and OBS
  capture observations without changing settings or playing/recording sound. Incomplete or
  stale evidence stays Not verified; intentional exclusions and idle apps are normal.
- 🎬 **Scenes.** Recall every level, mute and destination at once, from the header or a global shortcut.
- 🪄 **Apps find their bus on their own.** Discord goes to Voice, Spotify to Music, Steam and Proton
  games to Game, and Streamer.bot to Alerts. Every placement shows why it was made, and OBS and audio
  tools are never touched.
- 🧲 **Apps remember their bus.** Save an app’s bus with “Always” and it lands there again,
  including before Rostrum starts at your next login.
- 🎛️ **Control from anywhere.** Global hotkeys (push to talk, panic mute, scene switching), the
  tray, and the `rostrum` command or D-Bus for Stream Deck buttons and scripts. Optional
  auto-ducking turns Music down while you speak.
- 🛟 **Safe by design.** The virtual devices live in PipeWire, so audio keeps flowing if Rostrum
  quits or crashes.
- 🔒 **Private crash reports, your call.** In official builds, Rostrum asks after a crash before
  sending anything to Sentry. A report holds the crash location and software versions; names,
  paths, device names and installation IDs are stripped before send. You can read the exact
  report first. See [docs/privacy.md](docs/privacy.md).
- ⬆️ **Optional updates.** When enabled, a daily check contacts getrostrum.dev and GitHub.
  AppImages can automatically download and replace themselves after checking the release checksum,
  or wait for Install; checking and automatic installation have separate settings. Source installs are rebuilt manually;
  package-managed installs use their package manager. A real public-version upgrade is not yet tested.


## ℹ️ Overview

Rostrum splits your game, voice chat, mic, music, alerts and desktop audio into named buses. Each
bus goes to your headphones, to the stream, or to both. OBS captures Stream Mix and Rostrum Mic
separately. Tools like qpwgraph and Helvum show every port and every link. Rostrum hides the graph and gives you a mixing
desk instead: faders, meters, mute and solo, and scenes you can switch live.

**Released:** [Rostrum 0.5.0](https://github.com/rostrum-audio/rostrum/releases/tag/v0.5.0),
with an [x86_64 AppImage](https://github.com/rostrum-audio/rostrum/releases/download/v0.5.0/Rostrum-0.5.0-x86_64.AppImage).
The AppImage was functionally validated in clean Ubuntu 26.04 x86_64 with glibc 2.43,
PipeWire 1.6.2 and WirePlumber 0.5.13. It needs glibc 2.43 or newer: Ubuntu 26.04 works;
Debian 13 (2.41) and Fedora 43 (2.42) do not. That floor is not a guarantee
that every newer Linux distribution works. Other desktop/hardware combinations need
their own checks; source-build CI on Fedora and Arch does not validate this AppImage there.

### ✍️ Authors

Rostrum is made by [Rostrum Audio](https://github.com/rostrum-audio). More at
[getrostrum.dev](https://getrostrum.dev), where you can try an interactive demo of the window
in your browser.


## 🤔 Why Rostrum

Rostrum is for streamers on Linux with PipeWire who think in sources (game, voice chat, mic, music,
alerts) and in two mixes: what you hear and what the stream hears. It puts apps on their buses by
itself, sets up OBS for the two mixes, and keeps audio playing if it quits.

It is deliberately not:

- **A patchbay.** To see and connect every port, use [qpwgraph](https://github.com/rncbc/qpwgraph)
  or [Helvum](https://gitlab.freedesktop.org/pipewire/helvum).
- **An effects rack for every app.** Studio Voice processes only the mic. For app audio, use
  [EasyEffects](https://github.com/wwmm/easyeffects).
- **A Voicemeeter-style matrix of strips and buses.** For that, look at
  [Pulsemeeter](https://github.com/theRealCarneiro/pulsemeeter), [Weir](https://github.com/Mourty/Weir)
  or [BananaSplit](https://github.com/LudaLunizz/BananaSplit), which also runs on Windows and macOS
  and has an EQ on every channel and VBAN.

It is also not a MIDI controller host, yet. MIDI control is planned. Until then, use hotkeys,
OpenDeck or the command line.

Other PipeWire tools for streamers include [Pipeweaver](https://github.com/pipeweaver/pipeweaver),
which you set up from a web page, and [sink](https://github.com/NC1107/sink). These projects change
fast; check what they offer today. This list was checked in December 2026.

## 🚀 Usage

Five minutes to a split stream:

1. **Start Rostrum** with the AppImage ([download and launch](#appimage-040-x86_64)),
   from the app menu after a source install, or run `./build/src/app/rostrum`. Fully quit any
   existing instance first; closing its window may leave it in the tray.
2. **Run first-time setup.** Follow the short steps, with a summary at the end:
   - **Headphones:** press Test and a short chime plays only there.
   - **Mic:** speak and watch its meter.
   - **Apps and Buses:** whether apps go to their bus automatically, and which kind of app each bus receives.
   - **Startup:** launch at login (recommended) and start hidden in the tray.
   - **Privacy and Updates:** crash reports (send, ask, or never; official builds only) and update
     checks.
   - **OBS:** if OBS is installed, **Set Up OBS** shows the same preview as the OBS page (Rostrum
     creates its devices first), or **Next** to leave OBS for later. Also whether Rostrum follows OBS while it runs.
   - **Ready:** each choice in one list. Click one to change it, then press **Create Mix**.

   **Skip setup, just create the mix** on the first step (**Skip Setup** on later ones) keeps the choices made
   so far and creates the same mix with the defaults for the rest. Everything can be changed later in Settings.
   Settings groups the existing controls into General, Audio, Hotkeys, Integrations, and Application tabs.
   **General → Startup → Launch at login** writes an autostart desktop file with an absolute
   `Exec`: the quoted AppImage path or the full path to `~/.local/bin/rostrum`, followed by
   `--autostart`. It does not rely on `rostrum` being on the login session's `PATH`.

   ![First-time setup: a step list on the left, and how apps go to buses and buses go to your headphones and to OBS](docs/screenshots/wizard.png)

3. **Put apps on buses.** Start Discord, your game and Spotify. Rostrum recognises most apps and
   puts them on the matching bus by itself; the Apps page marks those **Auto** and says why ("Steam
   game", "Recognised as a voice chat app"). To change one, drag its chip onto another bus on the
   Mixer, or open Apps and press Move. Leave "Always" on and the app goes straight to that bus
   whenever Rostrum sees it, and from your next login on even before Rostrum starts. Take an app off
   its bus and Rostrum stops placing it. Right-click a strip → **Receives Automatically** to choose
   which kind of app each bus gets. Apps that report no name (Wine and Proton games) get a banner so
   you can name them once. Each app on the Apps page also has its own volume and Mute, without
   touching the rest of its bus; with "Always" on, they save with the scene.

   Unassigned audio tools and accessibility services appear in a collapsed **Audio tools and
   services** section. Expand it to use their existing controls. Search includes these streams;
   manually assigned tools appear in Playing now. Grouping does not change their audio routing.

   ![The Apps page: what is playing now, and the saved rules](docs/screenshots/apps.png)

4. **Pick destinations and levels.** Each bus goes to Headphones, Stream or Both. Defaults: Music → Stream (excluded from headphones), the other playback buses → Both, Mic → Stream with sidetone off. Each playback bus has a Headphones level and a Stream level. They start linked, so moving one moves the other by the same amount. Unlink a bus to set them apart: Game quiet in your ears and full on stream, or the other way around. A fader for a mix the bus does not reach is greyed out. The mic keeps one gain fader.
   Headphones Only removes the bus’s Stream Mix sends; Stream Only removes its headphone sends.
   Tick **Voice chat** on a playback bus to let the people on a call hear it too, for instance a
   Sounds bus for clips. The bus gets a third fader, "Voice chat", with its own mute button, and
   Discord and games hear it through "Rostrum Chat Mic" (see Studio Voice below). The Voice bus
   cannot send to voice chat, and it needs separate Headphones and Stream levels.
   This controls Rostrum’s outputs, not independent OBS application/headphone captures.
   The small slider under each playback bus sets its balance. If you listen on one ear, turn on
   Devices → Mono headphones.
5. **Add Rostrum to OBS.** Open the OBS page and press **Set Up OBS**. A preview lists every
   change: your mic source switches to **Rostrum Mic**, a **Rostrum Stream Mix** source joins
   every scene, and sources that would double audio (desktop audio, single-app captures) are
   muted, never deleted. With OBS running this goes through obs-websocket (included in
   OBS 28+; enable its server in OBS if needed; Rostrum reads the local port/password settings). With OBS closed, Rostrum edits the
   scene collection after backing it up. If Rostrum can't read every OBS audio source, the page says
   so and changes nothing. **Undo OBS Changes** puts back what was changed in the scene collection and profile OBS is on. The page also
   shows observed OBS capture targets from the PipeWire graph. "Set it up by hand" has the manual steps.

   For manual setup, add **Audio Output Capture** (or the PipeWire audio capture plugin)
   for **Rostrum Stream Mix** (`rostrum.stream.monitor` with PulseAudio capture). Set
   **Mic/Aux** or one **Audio Input Capture** to **Rostrum Mic** (`rostrum.mic`). Use one
   capture per output, not both a global and scene source for the same device. Disable
   or mute other desktop, headphone/default-monitor, raw-mic and application captures:
   they can double audio or bypass Headphones Only exclusions. A single Rostrum bus
   such as Desktop is not the Stream Mix. Check OBS track assignments and make a short recording.

   On the OBS page, **Check Again** runs the stream readiness check: it inspects controls, devices,
   channel routing and OBS capture observations. The card shows what needs attention; **Show checks**
   lists the rest. Results are Verified, Needs attention, Intentionally excluded/idle or
   Not verified. It does not change settings or play/record audio, and it cannot guarantee
   recorded tracks or audience sound. See [the check’s scope](docs/stream-readiness.md).

   ![Stream readiness results in an isolated demo; OBS capture remains Not verified](docs/screenshots/obs.png)

   *Readiness separates verified controls and routing from OBS capture that has not been verified.*

   **While you stream**, Rostrum follows OBS quietly over the same localhost connection, whenever
   OBS is open (Settings → Integrations → OBS → "Follow OBS while it runs"). The header shows a red **LIVE** badge
   and a **REC** badge with the elapsed time, and the tray tooltip says the same. If a stream
   starts with your mic muted, nothing reaching the stream mix, or OBS not recording Rostrum, a
   banner and a desktop notification say so. The same warning switches also cover a full PipeWire
   restart: OBS's audio clients do not reconnect, so Rostrum tells you to restart OBS after it
   rebuilds the mix (name-based Set Up OBS sources are fine; the break is OBS's pulse/PipeWire
   connection). Under "When OBS switches scenes" on the OBS page,
   pick a Rostrum scene for each OBS scene. When OBS puts that scene on program, Rostrum loads it
   at once, without asking, after saving the current scene if auto-save is on.

6. **Make more scenes.** Scenes recall every level, mute and destination, and changes save to the
   live scene by themselves. On the Scenes page, **New** starts an empty scene or one from a preset
   (Gaming, Just Chatting, Music Stream, Podcast, Be Right Back) that keeps your buses and app
   rules. Switch with Meta+Alt+PgDown or the scene menu in the header. Move Up and Move Down set
   the order that the header, the tray and the scene hotkeys follow; the badge shows each scene's
   hotkey number.
7. **Studio Voice (optional).** Open the Studio Voice page and turn it on, or press FX on the mic
   strip. Pick a sound (Natural, Studio, Noisy desk) — Broadcast is under Advanced — and adjust
   fine controls if you like. "Filter the mic for" chooses between the stream and every app, or only the
   stream; the Apps list below it switches single apps, and remembers apps that are not running.
   Discord and browsers get Studio Voice, audio tools such as Audacity keep the plain one. Your
   mic and the system's default input are never changed: apps are moved to "Rostrum Filtered Mic",
   which you can also pick in an app's own settings. While the mix runs, `rostrum.filtered` stays
   up: with filters on it is processed through micfx; with filters off, failed or unavailable it is
   a unity-gain bypass from the hardware mic, so name-pinned captures (including OBS) do not go
   silent when you toggle FX. OBS Set Up OBS still uses Rostrum Mic for the stream mic by default,
   which is filtered when filters are on. Rostrum's mic mute also silences Rostrum Filtered Mic, so
   call apps using it follow the mixer and OpenDeck mute. Apps recording the hardware mic directly
   keep their own mute controls.

   Once a bus sends to voice chat, apps that record your mic get "Rostrum Chat Mic" instead: your
   voice plus those sounds, even with Studio Voice off. Apps set to "Rostrum Filtered Mic" in their
   own settings keep your voice only. Mute Mic silences your voice but not the sounds; Panic mute
   silences both. In Discord, set noise suppression to None or Standard, because Krisp removes
   sound effects. Games that pick their input at start need a restart the first time. Push to talk
   only sends sounds while the key is held.

   ![The Studio Voice page: the on switch, the mic, the sound presets, Check Your Mic and who gets the filtered mic](docs/screenshots/micfilters.png)

8. **Check how you sound.** Under "Check Your Mic" (on Studio Voice and Devices, or Check Mic in
   the header's mic popup), press **Check Mic** and talk for 5 seconds. Rostrum plays the
   recording back in your headphones only, with Rostrum’s mic gain and filters,
   and says whether the level is good, too quiet or too loud. It does not test OBS or audience audio. "Hear yourself live" turns on
   sidetone, so you hear your mic as you talk.

If an app sits on a bus but its meter stays still and Mute does nothing, another program has moved
its audio somewhere else, usually Easy Effects with "Process all output streams" on. The app's chip
gets a warning outline and the Apps page says where it really plays; **Move Back** puts it on its
bus. Rostrum takes back such moves by itself in the first seconds after an app starts. To keep
Easy Effects on what you hear, choose Easy Effects Sink as Headphones on the Devices page: the
whole headphone mix then goes through it.

### Include in Twitch VOD

Track 1 is the live mix. Track 2 is the saved Twitch VOD.

`VOD` is reserved for the VOD master; a bus cannot be named VOD.

Each playback bus has an **Include in Twitch VOD** checkbox. Music is off the VOD mix by default. Game, Voice, Alerts, and Desktop are on. The mic has no checkbox; Rostrum Mic is on tracks 1 and 2.

A Headphones-only bus is in neither mix. Switching it back to Stream or Both keeps the checkbox as it was.

| Bus destination | Include in Twitch VOD | Audio destinations |
| --- | --- | --- |
| Stream or Both | On | Live stream and saved VOD |
| Stream or Both | Off | Live stream only |
| Headphones | Either | Neither mix |

**Set Up OBS** adds a named Audio Output Capture, "Rostrum VOD Mix", on track 2. It does not use Desktop Audio 2. The Set Up OBS preview lists:
- **Rostrum Mic** on tracks 1 and 2
- **Rostrum Stream Mix** on track 1
- **Rostrum VOD Mix** on track 2

Check these settings in OBS:
- **Settings → Stream:** Service is Twitch.
- **Settings → Output → Streaming:** Twitch VOD Track is on and uses track 2. In Advanced output mode, Audio Track (the stream's own) must be another track, normally 1. In Simple output mode the setting appears only with Enable Custom Encoder Settings on. It shows only when the service is Twitch, and Enhanced Broadcasting ignores it. With OBS running, Set Up OBS turns it on for you, except where that needs the stream's track or custom encoder settings changed.
- **Advanced Audio Properties:** Rostrum Mic has tracks 1 and 2 checked. Rostrum Stream Mix has track 1 checked. Rostrum VOD Mix has track 2 checked. Desktop Audio is off both tracks.

Stream readiness stays Needs attention until track 2 is selected and Rostrum VOD Mix is captured.

Watch out for leaks. Desktop Audio on track 2 puts Music back into the VOD. Leave Desktop Audio disabled or muted.

A local OBS recording uses its own track boxes. Track 2 in a recording is the VOD mix only if the recording is set to track 2.

How to check the VOD mix: run a short Twitch stream with music playing. The live replay has the music; the saved VOD does not.

### Recording tracks

On the OBS page, **Recording tracks** has its own preview and Undo, separate from **Set Up OBS**.
It sets up separate recording audio while OBS is connected and its outputs are stopped.
Occupied tracks default to **Keep OBS assignments**, preserving
both their sources and recording output selection. Empty tracks suggest track 3 Mic, track 4
Game, track 5 Voice, and track 6 Music. Choosing a Rostrum bus replaces that track's sources;
**Unused** explicitly clears its assignments and disables it in the recording output. Track 1
is the Stream Mix, track 2 is the VOD Mix, and tracks 3–6 capture the chosen buses.
OBS must use Advanced output mode and Standard recording.
**Review Recording Changes…** lists kept tracks, replacements, and sources to remove before Apply.
OBS track names are preserved.
Rostrum saves a separate recording backup and offers **Undo Recording Changes**.

Playback captures use each bus's existing monitor, including Headphones-only buses; recording
does not change their stream destination or Include in Twitch VOD flag. A bus mute silences
that bus capture. The capture is taken from the bus itself, before the Headphones and Stream
faders, so those levels do not change it; mute, balance and ducking do. The mic track captures
`rostrum.mic` with filters off and
`rostrum.filtered` with filters on (processed) or bypassed when filters are off; mic mute
silences both. After changing filters, review and apply the recording changes again.
Reconnecting does not switch the OBS source automatically.
Panic mute and Stream master mute silence the combined stream and VOD mixes; isolated playback tracks continue recording.
Assignments are saved by bus id for the OBS scene collection. Reconnecting checks them without
overwriting OBS edits. A matching configuration does not prove that a recording sounds right.

### ⌨️ Shortcuts

Default global shortcuts, rebindable in Settings or in System Settings → Keyboard → Shortcuts on Plasma:

| Action | Shortcut |
| --- | --- |
| Mute mic | Meta+Alt+M |
| Mute all playback to stream | Meta+Alt+S |
| Previous / next scene | Meta+Alt+PgUp / Meta+Alt+PgDown |
| Load scene 1–4 (in Scenes page order) | Meta+Alt+1 … Meta+Alt+4 |

More actions are there to bind in Settings → Hotkeys, with no shortcut by default: push to talk
and push to mute (act while the keys are held), panic mute (mic and stream at once; press again to
bring both back), sidetone on or off, mute headphones, Stream volume up and down (5 %), mic
filters on or off, check mic, load scene 5–8, and a mute for each playback bus. Push to talk, push to mute and panic are never saved.
When the Rostrum window is not in front, a hotkey that mutes, unmutes or switches scenes shows a
short on-screen message (Settings → General → "Show hotkey changes on screen").
If a shortcut you press in Settings → Hotkeys already belongs to another action, nothing changes
until you choose **Replace** (the other action loses it) or **Cancel**.

The tray menu has Show or Hide Rostrum, Mute Mic and Mute Stream (each checked while muted), Previous and Next Scene, a Scenes submenu, Restart Rostrum
(handy after installing a new build) and Quit.
Middle-click the tray icon to mute or unmute the mic, scroll on it to change the Stream master.

With a fader focused, Headphones or Stream: Up/Down 1 %, Page Up/Down 10 %, M mute, S solo,
1/2/3 Headphones/Stream/Both. Double-click a fader, a balance slider or the mic gain to reset it.
App menu → Compact View shrinks Rostrum to a small mixer (mic, scene, masters and a slim fader per
bus) that can stay on top of a game or OBS; it remembers its own size and comes back that way.
Ctrl+Z and Ctrl+Shift+Z undo and redo level and bus edits in the live scene (not solo, and never
the mic mute). Deleted scenes stay in Scenes → Recently Deleted for 30 days.
F6 moves focus between the header, the sidebar and the page.

### 🎛️ Command line and D-Bus

The `rostrum` command drives the running instance, for Stream Deck buttons, KDE Connect commands
or scripts. Without a running instance, the list options read the saved scenes and the other
options start Rostrum first.

```sh
rostrum --toggle-mic                 # also --mute-mic, --unmute-mic
rostrum --scene "Just Chatting"
rostrum --action panic_mute          # any id from --list-actions
rostrum --action toggle_mic_filters
rostrum --set-volume game=0.8        # both levels; game.phones or game.stream sets one. stream and phones are the masters
rostrum --list-scenes                # also --list-actions, --list-buses
```

Exit status: 0 done, 1 refused (unknown scene, bus or action, bad level), 2 Rostrum could not be
reached. With `--no-start`, a command only controls a running Rostrum and exits with status 2
when there is none, instead of starting it. The same controls are on the session bus as
`dev.getrostrum.Rostrum1` at `/dev/getrostrum/Rostrum/Control`. There is no network listener.
[docs/api.md](docs/api.md) lists every option, method, property and action id, with examples.

### OpenDeck

Install [OpenDeck](https://opendeck.nekename.me/) and open it once. In Rostrum, go to
Settings → Integrations → OpenDeck → Install. Rostrum extracts its bundled plugin, detects native and
Flatpak configuration folders, and asks which to use if both exist. Choose plugins folder… is
available for a custom location; it stays selected until cleared. Update and Repair replace only
Rostrum's plugin, preserving your OpenDeck profiles and other plugins. Python 3 is required.
Restart OpenDeck, then drag an action onto a key: Toggle mic, Panic mute, Switch scene, Toggle bus
mute, Volume down, Volume up, Studio Voice or Push to talk. Choose a scene or bus in the property inspector and keep
Rostrum running. Every action except Push to talk also works inside an OpenDeck Multi Action, where
Volume down and Volume up step once. Toggle mic has a
Play sound option, enabled by default: a short descending cue confirms muted, and an ascending
cue confirms live. Cues use `pw-play` and go only to Rostrum's headphones mix; muted headphones
also mute the cues. No cue plays if Rostrum cannot confirm the state. Disable Play sound in the
key's property inspector for silent operation. Sound volume adjusts just the cues from 0–100%;
50% matches the original level, and the setting is saved per key.

Keys follow Rostrum as it changes. Panic mute shows when panic is on, Switch scene shows when its
scene is live, and Toggle bus mute has separate live and muted art. A level or mute changed in
Rostrum's window or by another client shows on the volume and bus keys straight away; with a
Rostrum from before the change signals, within a second. Studio Voice switches the mic
filters on or off; Voice on means switched on, and the Studio Voice page says whether they are
running. Push to talk keeps the mic live while the key is held and shows Talking. If panic or
push to mute keeps the mic muted anyway, the key shows Blocked. The deck and the Push to talk
hotkey share one hold, so releasing either one ends it.

Volume down and Volume up step a bus by the key's Step (5% by default) and repeat while held. The
Side setting (Both, Stream, My headphones, Voice chat) on them and on Toggle bus mute moves or mutes one side
only: a Stream key never changes what you hear, and a "for me" key never puts a muted bus back on
the stream. Voice chat on Toggle bus mute sets up the bus's voice chat on the first press, then
mutes and unmutes the sounds in voice chat without moving any app. The mic and the masters have one level: a side key on them reads Both only, except
the Stream master set to Stream and the Headphones master set to My headphones. Keys show percent
of fader travel. These need Rostrum on D-Bus; in CLI mode they show
Unavailable.

When a Rostrum update brings a newer plugin and an older one is installed, Rostrum shows one
notification about 10 seconds after it starts, once per plugin version. If the plugin is replaced
by an older one after you updated it, for example by Rostrum 0.4.0's Repair, the notification comes
again. Its Update button does what Settings → Integrations → OpenDeck → Update does; restart
OpenDeck afterwards. Clicking the notification opens Settings.

The plugin keeps its own connection to the session D-Bus, so a hold ends if the plugin stops. When
it cannot connect, it uses `rostrum --no-start` instead and tries D-Bus again every 5 seconds.
Until then Push to talk shows Unavailable, and Panic mute, Switch scene and Studio Voice show plain
titles, since the command line reports no live state. It never opens the deck or starts Rostrum.
Older Rostrum versions without `--no-start` cannot use the CLI fallback.

Flatpak OpenDeck starts the plugin outside its sandbox with `flatpak-spawn --host`, which the
Flathub build allows. The plugin then uses the desktop's session bus like a native install, so no
`flatpak override` is needed. Python 3 must be installed on the host.

**Known issue in Rostrum 0.2.0 to 0.4.0: Repair can replace a newer OpenDeck plugin with 1.2.0.**
These versions bundle plugin 1.2.0 and don't recognize later plugins. If Rostrum 0.5.0 or later (or
a build from main) installed a newer plugin, they show it as incomplete under Settings →
Integrations → OpenDeck and offer Repair. Don't click Repair there: it installs 1.2.0, which has
only Toggle mic, Panic mute, Switch scene and Toggle bus mute, so keys set to Volume down, Volume
up, Studio Voice or Push to talk stop working. They never do this unless you click Repair. If it
already happened: start Rostrum 0.5.0 or later, open Settings → Integrations → OpenDeck, click
Update, then restart OpenDeck. Rostrum 0.5.0 and later show Installed (newer) and leave a newer
plugin alone.

Manual copy fallback: copy `tools/opendeck/dev.getrostrum.Rostrum.sdPlugin` into the plugins
folder shown by OpenDeck settings: **Open config directory**, then `plugins`. Flatpak OpenDeck
uses its own config directory. Restart OpenDeck and drag one of the eight actions onto a key.

Test without hardware: `python3 -B tools/opendeck/test_plugin.py`.
Manual check: with OpenDeck and Rostrum running, press a Toggle mic key and confirm that the
mixer's Mic strip matches its Mic live / Mic muted title.

### ⚙️ Defaults

- Default scene name: `Live`.
- Six buses: Mic, Game, Voice, Music, Alerts, Desktop (at most 12).
- Music bus destination: Stream. Other playback buses: Both. Mic: Stream, sidetone off.
  Every bus balance is centred. Mono headphones: off.
- Assign apps automatically: on. Game, Voice, Music, Alerts and Desktop each receive their own kind
  of app; Desktop gets everything else that is recognised. The Mic bus receives nothing.
- Solo is not saved in the scene.
- Scene fade: off (scenes switch at once). Auto-ducking: off; when on, your mic turns Music down by
  12 dB while you speak. Neither is saved in scenes.
- Mic filters (Studio Voice): off. When on: the Studio sound, for the stream and every app except audio tools.
  A setting, not part of a scene.
- If your saved mic is unplugged, the stream mic stays silent until it comes back. No other mic
  goes live unless you turn on "Use another mic while mine is unplugged" on the Devices page.
- Closing the window hides it to the tray (when the desktop has one); minimizing just minimizes.
  Both are switches in Settings → General. Quit from the tray or Settings.
- Scroll-to-adjust faders: on. Confirm scene switch: off. Launch at login: off until you turn it
  on (setup recommends it).
- Crash reports: ask after a crash. Update checks: once a day. Automatic install: on, for the
  AppImage only.
- Follow OBS while it runs: on (localhost only, read-only). Warn when a stream starts with a
  problem (and when OBS loses Rostrum after a PipeWire restart): on. No OBS scenes mapped.

### 🗂️ Where things live

- Settings and scenes: `~/.config/rostrum/` (TOML). Log: `~/.local/state/rostrum/rostrum.log`.
- Deleted scenes: `~/.config/rostrum/trash/`, kept 30 days. The setup from before a restore:
  `~/.config/rostrum/backups/`. Settings → Application → Advanced → Back Up Settings… writes settings, hotkeys,
  devices and scenes to one file, without crash report and update choices, window state or when
  apps were last seen.
- Crash reports waiting to be sent or discarded: `~/.local/state/rostrum/crashes/` (at most 10,
  none older than 30 days), and sentry-native's own database in `~/.local/state/rostrum/sentry/`.
- App rules for the next login: `~/.config/pipewire/pipewire-pulse.conf.d/50-rostrum.conf` and
  `~/.config/pipewire/client.conf.d/50-rostrum.conf`. They match apps' playback only, never their
  mic. Nothing is written to `~/.config/wireplumber/`.
- Autostart, when on: `~/.config/autostart/dev.getrostrum.Rostrum.desktop`.

Rostrum's virtual devices live in PipeWire, not in the app, so audio keeps flowing if Rostrum quits
or crashes. To remove Rostrum completely, quit it, delete the files above, and run
`systemctl --user restart pipewire pipewire-pulse wireplumber` to drop its devices. If OBS was
open, restart OBS too: a full PipeWire restart drops OBS's Rostrum audio clients, and Rostrum
reconnecting does not bring them back (Rostrum shows a banner and notification when Follow OBS
and the warning switch are on).


## ⬇️ Installation

### AppImage 0.5.0 (x86_64)

Download [Rostrum-0.5.0-x86_64.AppImage](https://github.com/rostrum-audio/rostrum/releases/download/v0.5.0/Rostrum-0.5.0-x86_64.AppImage)
and [SHA256SUMS](https://github.com/rostrum-audio/rostrum/releases/download/v0.5.0/SHA256SUMS)
into the same folder. [Release notes and compatibility limits](https://github.com/rostrum-audio/rostrum/releases/tag/v0.5.0).

```sh
sha256sum -c SHA256SUMS
chmod +x Rostrum-0.5.0-x86_64.AppImage
./Rostrum-0.5.0-x86_64.AppImage
# If FUSE is unavailable:
./Rostrum-0.5.0-x86_64.AppImage --appimage-extract-and-run
```

Fully quit an existing instance through tray/menu **Quit** before launching another build.
The AppImage and source installation share settings, scenes and routing rules; a second launch
can activate the old process. Changing XDG paths alone does not isolate audio.

The validated AppImage environment is **Ubuntu 26.04 x86_64, glibc 2.43, PipeWire 1.6.2,
WirePlumber 0.5.13**. The AppImage needs glibc 2.43 or newer: Ubuntu 26.04 works; Debian 13
(2.41) and Fedora 43 (2.42) do not. aarch64 is unsupported by this artifact. Qt/KDE/QML
and icons are bundled; host development packages are not required. A working audio session,
desktop D-Bus, X11 or Wayland, graphics/font libraries and FUSE (for mounted launch) are required.
The clean runtime’s host packages and [dependency/source/replacement instructions](docs/appimage-dependencies.md)
are documented in [releasing.md](docs/releasing.md#what-gets-published).

### Build from source

These dependency lists are for building Rostrum, not for running the AppImage. Source-level
requirements are Qt 6.5+, KDE Frameworks 6.8+, PipeWire 1.4+ and WirePlumber 0.5+. Meeting
these minimum versions does not establish AppImage compatibility.

### 🟠 Kubuntu / Ubuntu

Ubuntu 26.04 or newer (24.04 has Qt 6.4 and no KDE Frameworks 6):

```sh
sudo apt install build-essential cmake ninja-build pkg-config extra-cmake-modules \
  libpipewire-0.3-dev libtomlplusplus-dev qt6-base-dev qt6-declarative-dev qt6-websockets-dev \
  libkirigami-dev kirigami-addons-dev libkf6coreaddons-dev libkf6dbusaddons-dev \
  libkf6i18n-dev libkf6globalaccel-dev libkf6statusnotifieritem-dev \
  qml6-module-org-kde-kirigami qml6-module-org-kde-kquickcontrols qml6-module-org-kde-desktop \
  qml6-module-org-kde-kirigamiaddons-formcard qml6-module-org-kde-kitemmodels \
  qml6-module-qtquick-dialogs qml6-module-qtcore qt6-svg-plugins \
  pipewire pipewire-pulse wireplumber
```

### 🎩 Fedora

Fedora 43 or newer (checked on Fedora 44):

```sh
sudo dnf install gcc-c++ cmake ninja-build pkgconf-pkg-config extra-cmake-modules \
  pipewire-devel tomlplusplus-devel qt6-qtbase-devel qt6-qtdeclarative-devel qt6-qtwebsockets-devel \
  kf6-kirigami-devel kf6-kcoreaddons-devel kf6-kdbusaddons-devel kf6-ki18n-devel \
  kf6-kglobalaccel-devel kf6-kstatusnotifieritem-devel \
  kf6-kirigami-addons kf6-kdeclarative kf6-qqc2-desktop-style kf6-kitemmodels qt6-qtsvg \
  pipewire pipewire-pulseaudio wireplumber
```

### 🔷 Arch Linux

Arch is a rolling release; these packages were last checked on 3 October 2026 (Qt 6.11, KDE
Frameworks 6.30):

```sh
sudo pacman -S --needed base-devel cmake ninja extra-cmake-modules tomlplusplus \
  qt6-base qt6-declarative qt6-websockets qt6-svg \
  kirigami kirigami-addons kcoreaddons kdbusaddons ki18n kglobalaccel kstatusnotifieritem \
  kdeclarative qqc2-desktop-style kitemmodels \
  pipewire pipewire-pulse wireplumber
```

### 🔨 Build and install

From a clone of this repository (`git clone https://github.com/rostrum-audio/rostrum && cd rostrum`):

```sh
cmake -S . -B build -G Ninja
cmake --build build
cmake --install build --prefix ~/.local
```

Installing into `~/.local` adds the app menu entry, the icon and the System Settings shortcut page.

### 📋 Source-build requirements

- Linux with PipeWire 1.4 or newer and WirePlumber 0.5 or newer. PulseAudio is not used or required.
- Qt 6.5+ (Base, Declarative, WebSockets and SVG), KDE Frameworks 6.8+ (Kirigami, CoreAddons,
  DBusAddons, GlobalAccel, I18n, StatusNotifierItem, and at run time KDeclarative, KItemModels and
  QQC2 Desktop Style), Kirigami Addons, toml++ 3, CMake 3.22+ and C and C++20 compilers.
- Noise removal uses RNNoise. With your distro's rnnoise development package installed it links
  that; otherwise CMake downloads the pinned RNNoise 0.2 release at configure time and compiles it
  in. `-DROSTRUM_RNNOISE=system`, `bundled` or `off` choose explicitly (`off` builds the mic
  filters without noise removal).

For source builds on another distro, install the same components under its own package names. CI builds the app on
Ubuntu, Fedora and Arch with the lists above, runs the tests and starts it once to catch missing
QML modules.

Smoke-tested on **Kubuntu 26.04 LTS, KDE Plasma 6 on Wayland**, PipeWire 1.6.2, WirePlumber 0.5.13,
Qt 6.10, KDE Frameworks 6.24.


## 💭 Feedback and Contributing

- 🐛 Found a bug or want a feature? [Open an issue](https://github.com/rostrum-audio/rostrum/issues).
- ✉️ Questions and feedback: hello@getrostrum.dev
- 🔒 Security problems: security@getrostrum.dev. See [SECURITY.md](SECURITY.md).

Contributions are welcome: start with [CONTRIBUTING.md](CONTRIBUTING.md), and please follow the
[Code of Conduct](CODE_OF_CONDUCT.md). Run `ctest --test-dir build` before sending a change.
Headset, OBS and reboot checks stay manual: walk through [docs/manual-tests.md](docs/manual-tests.md)
for anything that touches audio routing. Rostrum ships in English only so far; to add a language,
see [Translating](CONTRIBUTING.md#translating).

### 🛠️ Development

```sh
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build
./build/src/app/rostrum
```

Configure with `-DROSTRUM_BUILD_APP=OFF` to build only the engine, tools and tests.
Logs go to `~/.local/state/rostrum/rostrum.log`; a crash appends a backtrace there. Official
builds use `cmake --preset official`, which turns on crash reports to Rostrum's Sentry project and
fetches a pinned sentry-native release at configure time; other builds have no crash reporting.
`-DROSTRUM_UPDATE_URL=…` points updates at your own feed. See [docs/privacy.md](docs/privacy.md)
for both, and for testing against a local server.


## 📖 Further reading

- [How the audio side works, and why](docs/audio.md)
- [Control API: the `rostrum` command and D-Bus](docs/api.md)
- [Crash reports and updates: what is sent, and when](docs/privacy.md)
- [Manual test plan](docs/manual-tests.md)
- [Isolated audio safety integration tests](tests/integration/README.md)
- [Releasing](docs/releasing.md)
- [Changelog](CHANGELOG.md)
- [Security policy](SECURITY.md)
- [Contributing](CONTRIBUTING.md) and [Code of Conduct](CODE_OF_CONDUCT.md)
- [Accessibility](ACCESSIBILITY.md)
- [getrostrum.dev](https://getrostrum.dev)


## 📄 License

Apache-2.0. See [LICENSE](LICENSE).

The mic filter plugin can include [RNNoise](https://github.com/xiph/rnnoise) (BSD-3-Clause); such
builds install its licence as `share/licenses/rostrum/RNNoise-COPYING`.
