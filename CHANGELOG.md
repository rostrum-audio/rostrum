# Changelog

What changed in each Rostrum release, newest first. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/). Release dates are in New York time, as
in the release notes. Each release's page has its notes and downloads:
[Releases](https://github.com/rostrum-audio/rostrum/releases).

## [Unreleased]

<!-- TODO: check. main has 38 commits since v0.4.0 (git log v0.4.0..main), including OpenDeck
     volume keys, Java app names and Rostrum Chat Mic. Add their entries here before the next
     release. -->

### Added

- D-Bus signals `BusLevelsChanged` and `BusChatChanged` send the rows of `ListBusLevels` and
  `ListBusChat` when one changes, at most once every 50 ms each, so motor faders and key lights
  can follow Rostrum without polling.
- OpenDeck plugin 1.6.0 follows those signals, so volume and bus keys show a level or mute
  changed elsewhere straight away instead of within a second. With an older Rostrum it reads the
  lists every second, as before.
- D-Bus property `MicDeviceMuted` is true while the mic Rostrum captures is muted outside
  Rostrum, in another mixer or with the desktop's mic-mute key, so a mute light can show that the
  stream does not hear the mic. `MicMuted` stays Rostrum's own mute.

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

[Unreleased]: https://github.com/rostrum-audio/rostrum/compare/v0.4.0...HEAD
[0.4.0]: https://github.com/rostrum-audio/rostrum/compare/v0.3.0...v0.4.0
[0.3.0]: https://github.com/rostrum-audio/rostrum/compare/v0.2.0...v0.3.0
[0.2.0]: https://github.com/rostrum-audio/rostrum/compare/v0.1.0...v0.2.0
[0.1.0]: https://github.com/rostrum-audio/rostrum/releases/tag/v0.1.0
