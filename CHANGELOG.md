# Changelog

What changed in each Rostrum release, newest first. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/). Release dates are in New York time, as
in the release notes. Each release's page has its notes and downloads:
[Releases](https://github.com/rostrum-audio/rostrum/releases).

## [Unreleased]

## [0.5.1] - 2026-12-29

### Changed

- Playback strips label the Headphones and Stream faders, and Voice chat when that fader is
  shown.
- Hotkey capture no longer opens the desktop's global-conflict dialog on top of Rostrum's
  Replace/Cancel prompt.
- Mixer faders expose their dB level to accessibility; the Chat Mic status label has a name and
  description.
- Crash-report wording matches what is sent: names, paths and installation IDs are stripped;
  absolute “no personal data / no IDs” claims are gone.
- First-run Skip Setup is disabled while the mix or OBS prepare is in progress, and a failed
  settings write shows a toast instead of finishing setup silently.

### Fixed

- Rostrum now warns when Bluetooth headphones stay in an error state for two seconds, even
  if nothing else changes in PipeWire.
- The README’s “download and launch” link now opens the AppImage installation instructions.
- The update feed now uses the same New York release date as the changelog and app metadata.
- AppImage update downloads include every received byte in the SHA-256 check, so a multi-chunk
  reply cannot fail the checksum when the file is intact.
- Skipping setup during “Set Up OBS…” no longer opens the OBS dialog over the Mixer afterward.
- Turning Always off still keeps an app on its bus when the Apps row key differs from the stream
  identity (for example a Name rule on WEBRTC VoiceEngine for Discord).
- Studio Voice keeps the original and noise-reduced voice in time when Strength is below
  100%. Noise removal adds 40 ms of delay.
- Chat Mic treats Discord's WEBRTC capture and named Discord playback as the same app for the
  loop guard, so a Discord-on-Sounds loop is detected reliably.
- Studio Voice recovers when its filter ports reappear after the load window, instead of staying
  Failed.
- Separate Headphones and Stream levels retry after a send-port timeout instead of staying
  unavailable until a rebuild.
- The mic gain fader no longer offers unused Solo and destination shortcuts.
- Renaming a bus keeps the typed name when focus leaves the field (Escape still cancels).
- Stream readiness follows enabled OBS groups and nested scenes instead of collapsing to Not
  verified for the whole capture group.
- Command-line controls applied at startup stop after the first refused option, so a bad scene
  name does not keep applying later flags.
- Portal global-shortcut failures use the same “already uses this shortcut” wording as
  KGlobalAccel when the portal cannot name the conflicting app.
- OpenDeck Install/Update/Repair re-checks for a newer bundled plugin afterward, so the notice
  can appear without restarting Rostrum.
- OBS recording setup walks nested scenes (not only groups) and keeps a partial snapshot when a
  nested list fails.

## [0.5.0] - 2026-12-04

### Added

- Tick **Voice chat** on a playback bus so Discord and games hear that bus through
  **Rostrum Chat Mic** (your filtered mic plus those clips). The bus gets a Voice chat fader and
  mute; Mute Mic silences your voice but not the clips; Panic mute silences both.
- Java apps are identified by the program they run (including Flatpak host processes), so
  RuneLite inside Bolt goes on Game instead of a generic Java name.
- OpenDeck plugin actions: Volume down and Volume up (with Side and Step; repeat while held),
  Studio Voice, and Push to talk. Toggle bus mute can take a bus off the stream or off your
  headphones only. Every action except Push to talk works inside an OpenDeck Multi Action.
- D-Bus can step one mix, read both Headphones and Stream levels, take a bus off one side, list
  voice-chat rows, and report whether Chat Mic is active (`StepBusVolume`, `ToggleBusInMix`,
  `ListBusLevels`, `ListBusChat`, `PerMixLevels`, `ChatMic`). The command line keeps the earlier
  subset (`--set-volume`, `--list-buses`, and the other options already listed in `docs/api.md`).
- D-Bus signals `BusLevelsChanged` and `BusChatChanged` send those list rows when one changes, at
  most once every 50 ms each, so motor faders and key lights can follow Rostrum without polling.
- OpenDeck plugin 1.6.0 follows those signals, so volume and bus keys show a level or mute
  changed elsewhere straight away instead of within a second. With an older Rostrum it reads the
  lists every second, as before.
- D-Bus property `MicDeviceMuted` is true while the mic Rostrum captures is muted outside
  Rostrum, in another mixer or with the desktop's mic-mute key, so a mute light can show that the
  stream does not hear the mic. `MicMuted` stays Rostrum's own mute.
- A control API reference (`docs/api.md`) and this changelog.

### Fixed

- `rostrum --no-start` with no other option exits with status 0 when Rostrum is running, instead
  of 2.
- Settings no longer offers to replace a newer OpenDeck plugin with Rostrum's older one. It shows
  Installed (newer) and leaves the plugin alone.
- The OpenDeck update notice comes back if, after you updated the plugin, an older Rostrum put its
  own plugin back.
- A quit started by SIGTERM, SIGINT or SIGHUP (logging out, for example) that hangs now ends after
  5 seconds, instead of leaving Rostrum running until it is killed.
- Global shortcuts through the desktop portal are no longer bound again after the session bus has
  gone, which could make Rostrum crash with Qt before 6.11.3.
- A level or mute changed in another mixer on one of Rostrum's devices within a second of
  Rostrum's own change to it is now set back when that second is up. Before, it could stay until
  something else happened in PipeWire, while the lists and signals showed Rostrum's value: an
  outside unmute of Rostrum Mic right after muting it could leave the mic on stream.
- The same for Studio Voice controls: a change made elsewhere within a second of Rostrum's own
  write is put back when that second is up.
- Bluetooth headphones and mics are remembered across reconnects, with clearer A2DP recovery.
- Check now works again after an update is ready.
- Removing a PipeWire link no longer deletes the wrong object when PipeWire has already reused
  that registry ID.
- Studio Voice's primary value labels update while you drag the controls.

## [0.4.0] - 2026-11-19

The AppImage needs glibc 2.43 or newer: Ubuntu 26.04 works; Debian 13 (2.41) and Fedora 43
(2.42) do not.

### Added

- Each playback bus has Headphones and Stream levels, linked so existing scenes sound the same.

### Changed

- Rostrum needs PipeWire 1.4 or newer.
- Studio Voice adds 20 ms of delay instead of 10.

### Fixed

- Studio Voice no longer crackles in the headphones.
- Studio Voice starts properly on PipeWire 1.4 instead of falling back to an unfiltered mic.

## [0.3.0] - 2026-11-17

### Added

- Rostrum warns when OBS loses its captures.
- A hotkey that clashes asks before it replaces another.

### Changed

- Every page is redesigned.
- The mic filters are now Studio Voice, with a de-esser and clearer defaults.

### Fixed

- Links and app routing recover after PipeWire or WirePlumber restarts.

## [0.2.0] - 2026-10-26

### Added

- Choose which buses reach your Twitch VOD.
- Record buses on separate OBS tracks.
- Control the mix with OpenDeck.

### Fixed

- Settings restore, OBS recording controls and status warnings, autostart entries, and AppImage
  packaging.

## [0.1.0] - 2026-10-04

First release.

### Added

- Buses, two mixes, scenes, OBS setup and live status, mic filters and mic check, global shortcuts
  and remote control, automatic app assignment, undo, a compact window, private crash reports and
  updates.
- Stream readiness checks show controls, devices, routing and observed OBS captures with scoped
  results and expandable evidence.
- An x86_64 AppImage, validated on Ubuntu 26.04 with glibc 2.43, PipeWire 1.6.2 and WirePlumber
  0.5.13. Compatibility with other environments is not established.

<!-- TODO: check. The v0.1.0 tag message and metainfo also say live output exclusions and mic
     delivery across PipeWire quantum changes were fixed. Those fixes came during the 0.1.0
     candidates, before any release, so they are not listed as Fixed. -->

[Unreleased]: https://github.com/rostrum-audio/rostrum/compare/v0.5.1...HEAD
[0.5.1]: https://github.com/rostrum-audio/rostrum/compare/v0.5.0...v0.5.1
[0.5.0]: https://github.com/rostrum-audio/rostrum/compare/v0.4.0...v0.5.0
[0.4.0]: https://github.com/rostrum-audio/rostrum/compare/v0.3.0...v0.4.0
[0.3.0]: https://github.com/rostrum-audio/rostrum/compare/v0.2.0...v0.3.0
[0.2.0]: https://github.com/rostrum-audio/rostrum/compare/v0.1.0...v0.2.0
[0.1.0]: https://github.com/rostrum-audio/rostrum/releases/tag/v0.1.0
