# Isolated audio safety tests

This suite runs the existing `rostrum-graphtest` driver (real Engine/PwContext,
no UI) against a fresh PipeWire daemon, WirePlumber policy manager and D-Bus
bus for **each scenario**. No real devices are discovered. No network calls,
telemetry or audio delivery outside the private graph are introduced.

## Requirements and execution

Linux with readable `/proc`, child subreapers and pidfd support (kernel 5.3+
with these syscalls allowed), Python 3.9+ (standard library), PipeWire 1.x with `pipewire`, `pw-cat`,
`pw-cli`, `pw-dump`, `pw-link`, WirePlumber 0.5+ with its installed configuration
and scripts in `/usr/share/wireplumber`, `dbus-daemon`, and `pipewire-pulse` and `pacat` for the
rule fragment test. On Ubuntu 26.04 the additional runtime packages are
`pipewire-bin pipewire-pulse pulseaudio-utils wireplumber dbus python3`.
Build dependencies remain those documented in the main README.

```sh
cmake -S . -B build -DROSTRUM_AUDIO_INTEGRATION_TESTS=ON
cmake --build build
ctest --test-dir build -L audio-integration --output-on-failure
python3 tests/integration/audio-safety.py \
  --driver build/tools/rostrum-graphtest/rostrum-graphtest --runs 20
# Focused mic-filter scheduling/restart regression (add --denoise for an RNNoise build):
python3 tests/integration/mic-filter-scheduling.py \
  build/tools/rostrum-graphtest/rostrum-graphtest build/lib/rostrum/librostrum-dsp.so
```

`--scenario startup|destinations|microphones` selects one scenario for diagnosis;
the default is all three. Every run/scenario must finish; failure stops the batch
and reports the completed clean-run count. Missing tools, incompatible policy,
stalled recordings and timeouts fail rather than skip. CTest registration is
opt-in; CI enables it on the existing Ubuntu 26.04 unit-test container. CTest
also runs the fixture guard, live negative-control and lifecycle regression tests. Tests are serialized
and have a 180-second outer deadline; each observed-state wait has a 12-second
deadline and each command has a 3-second deadline.

## Isolation and cleanup

A mode-0700 temporary tree provides private HOME, runtime, configuration, data,
state and cache directories. Child environments are built from scratch, retaining
only PATH and setting locale explicitly. PipeWire clients use an absolute private
socket and private client configuration. Before policy or Rostrum starts, the
suite verifies the socket ownership/type and a per-session UUID on the daemon's
Core; each graph observation repeats this check. A missing or symlinked socket or
wrong identity aborts. WirePlumber reads a private copy of the installed config,
with a dedicated policy profile disabling audio, Bluetooth and video hardware
monitors, logind, portal permission store and device reservation. Its installed
scripts are explicitly pinned to `/usr/share/wireplumber`. Both D-Bus addresses
point to a private bus without service activation directories.

Every spawned job, including short-lived inspection commands and nested runners,
has a dedicated Python supervisor. The supervisor enables Linux child-subreaper
behavior **before** launching the worker, so descendants whose parent exits are
adopted by that supervisor. It launches only that job. The caller pins the
supervisor's identity before granting permission to launch the worker; unsupported
pidfds/subreapers abort instead of running unsupervised.

Cleanup closes a private control socket. The supervisor snapshots its own process
tree, opens a pidfd for each descendant and verifies its birth identity, kernel
pidfd identity and ancestry. It sends signals through those pinned kernel handles,
never stored numeric PIDs or process-group IDs. Mismatches are rejected and the
owned tree is observed again. Reaping a leader therefore does not lose ownership
of adopted descendants; numeric PID reuse cannot redirect a pidfd signal.

SIGINT, SIGTERM and SIGHUP abort live work in the scenario runner, fixture program
and lifecycle regression driver. Once session cleanup starts, those signals are
deliberately ignored until reclamation finishes; a first signal arriving only at
that phase is not evidence of a live-work interruption. A dedicated fixture check
delivers all three signals during cleanup and requires reclamation to finish.
Supervisor startup inherits a blocked signal mask until its
handlers are installed, so interruption during interpreter startup also cleans up.
The fixture has an outer cleanup guarantee covering unittest interruption and its
nested runner. Registration is protected against handled signals. Each supervisor
requests SIGTERM, escalates to SIGKILL after three seconds, reaps adopted children
and acknowledges completion only when the kernel's `waitpid` reports `ECHILD`
(no remaining children). An empty `/proc` snapshot alone is never sufficient. The caller waits
at most eight seconds per job. A cleanup deadline failure is reported, ownership
is retained for continued reclamation, and the private tree is retained for
diagnosis; it is never reported as successful cleanup. Cleanup attempts all jobs
and preserves the original test exception when reporting additional cleanup errors.
Repeated successful cleanup is safe.

Reclamation and durable completion acknowledgement are separate: after kernel
`ECHILD`, the supervisor allows up to one second to publish the final status
atomically. A transient write failure remains recorded as the original operational
error and is surfaced by the caller even after a later write confirms reclamation.
The confirmed job can then be closed repeatedly and its private tree removed.
If final publication remains unavailable, the caller cannot confirm cleanup and
retains its handle and private resources, even if the supervisor actually reaped
every child. This path never converts missing status into successful cleanup.
The one-second publication window is inside the existing eight-second caller
deadline; filesystem operations that block beyond that deadline still fail closed.

TMPDIR points inside each private tree, so nested runners' resources stay under
the enclosing fixture. The enclosing tree is removed only after its supervised
jobs finish cleanup, and its original directory identity is checked before
removal. No directories are rediscovered from process command lines and no broad
process-name termination is used.

These guarantees assume an ordinary Linux process tree and working kernel syscalls
and `/proc`. Processes stuck in uninterruptible kernel sleep may outlast SIGKILL;
cleanup reports failure and retains ownership/resources. SIGKILL of the caller
cannot execute its directory cleanup; socket EOF still requests supervisor cleanup
but that path is best effort. SIGKILL of a supervisor, kernel crash or power loss
can strand descendants and private files. Hostile processes with the same UID or
root can interfere with private files and supervisors; this harness is not a
security sandbox against them. After such failures, inspect retained session data
and process identities; never use old PID/group IDs, wildcard deletion, or process
names to reclaim desktop audio processes.

Failure diagnostics print only the private graph and private child logs before
removal. Temporary trees contain deterministic test audio and supervisor status
while active; normal successful cleanup leaves no recordings or directories.
The supervisor is test tooling only: these changes do not alter the installed
application's routing, microphone fallback, persistence or runtime behavior.

## Verified scenarios

1. **Startup before buses:** a 440 Hz playback app names the not-yet-existing Game
   bus, initially plays through fake headphones, then moves to Game when Rostrum
   starts. Active links and captures at Game and Stream verify the intended route.
2. **Destination isolation:** Game set to phones produces a tone at fake headphones
   and recorded silence at Stream. Restarting the driver with Game set to stream
   reverses those assertions. Then one running engine and playback stream exercise
   Desktop through phones, stream, both and phones twice, without restarting the
   engine or playback client. Each change uses the real `setBusDestination` API;
   the driver observes an atomic private command file and acknowledges the request.
   Tests wait for that acknowledgement and observed graph state, require every
   excluded-destination link (including inactive links) to disappear, and capture
   both channels at the intended and excluded outputs. Positive captures accompany
   silence assertions. This catches pending link-deletion state surviving registry
   ID reuse, which could leave a forbidden send after a live destination change.
3. **Saved microphone:** private saved settings select a named fake mic carrying
   330 Hz, while a higher-priority alternative carries 660 Hz. Removing the saved
   mic with fallback disabled leaves no input links and recorded silence at
   `rostrum.mic`; restoring its name recovers 330 Hz. With saved fallback enabled,
   removal routes 660 Hz, and restoration displaces the alternative and recovers
   330 Hz. A positive capture proves the alternative is live before removal.

Each capture requires half a second of real float32 buffers at 48 kHz. It checks
the last 300 ms, allowing initial graph/recording settling, on **every channel**.
Expected tones require RMS 0.04–0.1 and amplitude 0.07–0.13 at their known frequency.
Silence requires RMS at most 0.00001 (−100 dBFS). No buffers never counts as silence.
Polling checks graph state or recording progress rather than assumed startup sleeps.
Fixture controls reject missing/symlinked/wrong-identity sockets, discard ambient
overrides, test child/tree cleanup, reject absent expected audio, and prove that
an injected forbidden-destination signal fails the silence assertion. Lifecycle
regressions interrupt the fixture with SIGTERM/SIGHUP during both a live session
and its nested runner, also check SIGINT, exercise exited leaders and descendants
ignoring SIGTERM, reject stale/mismatched identities without signaling a sentinel,
verify repeated cleanup, handle a fork during SIGTERM and an incomplete process
snapshot, reclaim descendants after status-publication and diagnostic-write failures, retain startup
ownership, and preserve an original failure when cleanup also fails.
Final-status regressions inject both a one-time and a persistent failure specifically
on the completion write, require full descendant reaping, preserve the first error,
and distinguish confirmed repeatable cleanup from unacknowledged retained resources.

Live interruption tests use a private Unix socket inside the owned test tree.
After positive deterministic audio delivery, the fixture (or nested startup runner)
announces readiness, accepts the parent's arm request, acknowledges that it is held
and cannot advance to cleanup without interruption. The parent sends through a
pinned process identity and requires the matching live-phase signal exception,
exit code 1, real supervisor completion statuses copied before their files are
removed, no owned descendants and removal of the private tree. Nested runners use
the same hold and report their cleanup separately. Socket waits are bounded to
12 seconds; missing events fail, never skip or retry. The internal `--checkpoint`
argument activates this test-only protocol; ordinary scenario execution is unchanged.
Logs and process scans are not readiness synchronization. Cleanup still relies on
the existing subreaper/pidfd ownership and kernel `ECHILD` proof.

This replaces the raced log checkpoint in CI run 37190525757 (SIGINT saw exit 0).
The original failure evidence and cleanup-phase diagnostic remain in
`build-appimage-validation/out/hosted-97b5dd6-run37190536318/`. The exact phase of
that historical CI signal was not observed; the new protocol proves the intended
phase rather than assuming it from timing. No production audio behavior changed.

## Rule fragments

`audio_rule_fragments` (`rule-fragments.py`, needs `pipewire-pulse` and `pacat` from
`pipewire-pulse` and `pulseaudio-utils`) has the real exporter write both fragments for a
`name:SafetyPlayer=game` rule into the private configuration, then stops the driver so only the
fragments and WirePlumber place streams; the Game bus lingers as it does after a quit. A native
`pw-cat` and a PulseAudio `pacat` client (through a private `pipewire-pulse` identified by its
process and config name) each play 440 Hz and record from the default source, a fake mic carrying
330 Hz. Playback must carry the rule's `target.object` and reach Game with the tone. Each recording
must carry no rule target, be linked only from the fake mic and record 330 Hz. WirePlumber 0.5 does
not link a capture stream to a sink named by `target.object`, so the property check is what catches
a rule reaching a recording; the audio check proves the app still hears its mic.

## Stream replacement

`audio_stream_replacement` (`stream-replacement.py`) uses `rostrum-test-stream`
(`stream-recreate.cpp`), a playback client that, on request, destroys its stream and creates an
identical one in the same loop iteration, as browsers do. It opts out of WirePlumber's target
restore, so only Rostrum's router can place the new stream. With a `name:SafetyPlayer=game` rule
and Game sent to the stream only, each of three replacements must get the old node ID back with a
new `object.serial` (otherwise the run fails: it could not exercise ID reuse), be linked only to
Game, deliver 440 Hz there, and leave the fake headphones silent. Before the fix the router kept
the old stream's "already requested" state and left the replacement on the default sink.

## WirePlumber restart

`audio_wireplumber_restart` (`wireplumber-restart.py`) routes the same no-restore test app to
Game, then twice stops the private WirePlumber, waits until its `default` metadata is gone and
starts a new instance. Each time the app must be linked only to Game again, with 440 Hz at Game and
the Stream Mix and silence at the fake headphones. Before the fix Rostrum kept the old metadata's
`target.object` values in its cache, believed the app was still routed and left it on the default
sink.

## OBS capture lost after PipeWire restart

`audio_obs_capture_lost` (`obs-capture-lost.py`) runs a stand-in `obs` process and an OBS-named
`pw-cat` capture on `rostrum.mic`. After the baseline settles, a private PipeWire restart and
Rostrum reconnect without restarting that capture must set capture-lost via `--capture-lost-file`
on `rostrum-graphtest`. Killing the stand-in OBS during grace, or bringing the capture back
during grace, must leave the alert clear.

## PipeWire restart

`audio_pipewire_restart` (`pipewire-restart.py`) stops the private WirePlumber and PipeWire and
starts them again, twice: once with Rostrum reconnecting before the test app and once after it.
The run must reuse the old bus IDs and serials (it fails otherwise, since it could not exercise
ID reuse). Each time the app must be only on Game, Music muted again by solo, and Game must reach
the stream only. The driver reconnects when `--reconnect-file` holds a new request id, as the
app's retry timer would. This is a regression test, not a red one: it also passes without the
state reset on disconnect, because the first pass after reconnecting already drops per-ID state.

## Mic filter release

`audio_mic_filter_release` (`mic-filter-release.py`, registered when the DSP plugin is built)
leaves a call app on `rostrum.filtered` with its `target.object` in the metadata, stops the
driver, and starts it again without filters: once with `--mic-filters-unavailable` (settings
still enabled, no filter library) and once with filters turned off in settings. Each time the
app's target must be cleared, the app linked only from the mic and recording 440 Hz,
`rostrum.micfx` gone while `rostrum.filtered` stays, and the driver's log must show the app pointed
back before micfx was removed (and never `rostrum.filtered` removed), without the 3 s wait running
out. Before the fix the first start left the stale target for good, and both removed the nodes on
the first pass, before the metadata had been read.

## Filtered mic stays one object

`audio_mic_filter_filtered_stable` (`mic-filter-filtered-stable.py`, registered when the DSP plugin
is built) has an app record `rostrum.filtered` by its `object.serial`, then drives one running
driver (`--mic-filter-file`, the same engine calls as the settings page) through filters on, off,
on, failed (library cannot load) and recovered. Each time the filtered mic must keep the same
serial and be fed by exactly one source: `micfx` when processed, the raw mic when not, never both
(sampled by polling the graph while each request is in flight and while settling, so an overlap
shorter than one poll could be missed) and no leftover `micfx` link. The test was not run against
pre-fix code; the filtered-removal detection rests on the earlier mic-filter-release RED run. The app must record 440 Hz after each change,
and the recording may be silent only for one handoff (about 80 ms measured, limit 150 ms) starting
within 400 ms of a request. "Failed" is the plugin-unavailable path; the crash breaker's real
failure needs a PipeWire restart, which would change the serial. The 440 Hz tone passes the
high-pass filter, so processed and raw audio are told apart by links, not by sound.

## Mic filter crash breaker

`audio_mic_filter_breaker` (`mic-filter-breaker.py`, registered when the DSP plugin is built)
records the stream mic so the filter node runs, then restarts the private PipeWire twice. Both
losses must count as strikes, and the filter nodes must be gone afterwards. The breaker now times
from when the filter node began running with the graph, not from when controls were last sent.
The other side, that a restart with the filter node idle does not count, is not covered here:
every node in the private session stays running.

## Quit signals

`audio_quit_signals` (`quit-signals.py`, registered only when the app is built) runs the real
`rostrum` offscreen in the private session. The driver writes the default scene first; the test
adds a rule that mutes the test app. For SIGTERM, SIGINT and SIGHUP in turn, sent through a pinned
pidfd, the app's stream must be muted with Game silent while Rostrum runs, and after the signal
Rostrum must exit with status 0 and leave the stream unmuted, with 440 Hz back on the lingering
Game bus. Before the fix SIGTERM ended Rostrum with status -15 and left the app muted.

## Mic-filter scheduling regression

`audio_mic_filter_scheduling` is registered when the DSP plugin is built and audio
integration tests are enabled. It uses the real engine and plugin, with high-pass
filtering enabled and the other modules bypassed. It requires the deterministic
440 Hz signal at the fake hardware mic, Filtered Mic and Rostrum Mic, before,
during and after an ordinary capture client's 128/48000 latency request. Starting
and removing the client lets PipeWire negotiate its quantum normally; the test
sets no clock.force-quantum, fixed bounds, sleeps or relaxed signal thresholds. A
restart also installs a legacy persistent converter in the private graph and
requires its replacement plus correct delivery. The public virtual mic nodes
remain intact.

With `--denoise` (an RNNoise build, as CTest runs it) `rostrum.micfx` must carry
`node.force-quantum = 512`, and `pw-top` must show its driver at 512 while the
client asks for 128. Raising the private daemon's `clock.min-quantum` to 1024 must
replace the node with one forcing 1024, and restoring it must bring back 512, with
the 440 Hz delivery checked after each replacement. Without `--denoise` nothing is
forced and the driver must run the client's 128. That variant was already flaky on
`main` (about one run in two on a loaded desktop): the tone through the filter is
distorted while the graph runs 128-sample cycles. The private daemon runs without
realtime priority, which points at timing; the cause is not confirmed, and CTest
does not run this variant.

The old `rostrum.micfx` bare `audio.convert` used the default input/split direction.
After quantum changes its partial-buffer state could yield alternating silent
blocks. This was reproduced with no filter and with PipeWire's built-in copy
filter as well as Rostrum's DSP, ruling out RNNoise and AppImage bundling as
necessary causes. Explicit output/merge direction consumes and flushes the DSP
input per quantum; existing converters with the old creation properties are
replaced on startup. Changing the fake mic's driver role alone did not fix the
transition failure, so that candidate change was discarded. The fixture's clock
selection and original signal oracle are unchanged.

This is focused scheduling and migration coverage, not a hardware timing or
subjective filter-quality test. The packaged validator separately checks 440 Hz
delivery across a latency request, 20 Hz attenuation and RNNoise loading.

On 2026-10-04 the user reported that the updated normal build was working in
manual use so far. This is limited confirmation of ordinary use, not a confirmed
pass for a specific microphone recording, hardware matrix or other release check.
The five successful clean packaged validations are automated evidence; they do
not turn unreported manual checks into passes.

## Per-mix levels

`audio_per_mix_levels` (`per-mix-levels.py`) drives `rostrum-graphtest` against a
private PipeWire/WirePlumber/D-Bus session with fake headphones. Each playback bus
feeds Headphones and Stream through `rostrum.<bus>.phones` and `.stream` send
nodes. The cases are:

- Headphones at 100% and Stream at 50% differ by about 18 dB on the two masters
  (`0.5³`), and the same ratio holds after graphtest exits without `--teardown`
- A restart keeps the same send node ids, and a continuous capture of
  `rostrum.stream` has no 20 ms window below −40 dBFS
- Starting with `ROSTRUM_TEST_SEND_PORTS_FAIL=1` (direct links) then again
  normally never leaves a double path (+6 dB) into the stream
- Send nodes have no `media.class`, so they do not appear as sinks or sources
- Soloing Music silences Game in headphones and leaves it on the stream
- With the ports-fail switch, every send is gone within the fallback window and
  the bus links straight into both masters at the Stream level
- With `--buses 11` and six tones, `pw-profiler -J` over 300 cycles: the median
  per-cycle sum of all send busy times stays under 100 µs

`Session.rms` shares its capture path with `capture`. Graphtest gains
`--volume bus[.phones|.stream]=v` and `--buses N`.

## Noise removal off the realtime thread

`audio_mic_filter_denoise_worker` is registered for RNNoise builds. It runs the
real engine and plugin with only noise removal on, a 440 Hz tone into the fake
mic and a recorder on Filtered Mic, and makes the plugin's worker thread sleep
60 ms before every tenth frame (`ROSTRUM_DSP_TEST_DENOISE_STALL=60:10` in the
private daemon's environment). `pw-profiler -J` then records how long
`rostrum.micfx` runs in each of at least 300 graph cycles:

- With `ROSTRUM_DSP_TEST_DENOISE_WAIT=1`, which makes `run()` wait for the worker
  as RNNoise inline did, at least five cycles must run 30 ms or more. This shows
  the measurement sees a held realtime thread. The worker starts sleeping when a
  frame is handed over and the frame is due a cycle later, so such a cycle holds
  the thread for about the stall minus one 10.7 ms cycle. A 40 ms stall was too
  short: on CI the longest hold was 29.93 ms.
- With the real worker, no cycle may reach 30 ms (the longest was 2 ms), and the
  private daemon's log must contain the plugin's late-frame line, so the stalls
  did happen.

A timer drives the private graph, so a stall there only delays the cycle; it
does not drop audio the way a USB headset's clock does. That is why the test
measures how long `rostrum.micfx` holds the thread rather than listening for
gaps. `tst_dsp` covers the plugin itself: a stalled worker never holds up
`run()` and its frames go out dry, at the reported latency (1920 samples with bundled RNNoise), and at real-time
pace the worker keeps up at 256, 512 and 2048-sample blocks.

## Sounds in voice chat

`audio_chat_mic` (`chat-mic.py`, registered when the DSP plugin is built; needs `pw-metadata`)
checks Rostrum Chat Mic. A bus with voice chat on feeds `rostrum.<bus>.chat` into
`rostrum.chatmic`, which also takes `rostrum.filtered` (the voice), and apps that record the mic
move onto it. Each case starts a fresh private session with saved scenes under the private config.
Their one playback bus, Sounds, goes to both mixes with VOD off and chat at full level. A 440 Hz clip
plays on Sounds and a 220 Hz voice feeds the fake mic. Both reach the chat mic at the test level:
the send's half gain makes up for summing two channels into one. A tone that must be absent has to
stay 40 dB below that level, and silence uses the harness's −100 dBFS bar. The call app is a
`pw-cat` recording with no target, so WirePlumber links it to the default source, the fake mic
(given priority 3000 so it beats the headphones' monitor).

`rostrum-test-registry` reads link endpoints and removals directly from the private PipeWire
registry. `pw-mon` waits for link info after binding and can print a later removal first. The
monitor confirms the initial Chat Mic link before each watch and drains pending events
with a final core sync. The cases are:

- `clip_reaches_chat_once`: the clip is on the chat mic and on the Stream Mix at the bus level (a
  second path would double it), and `rostrum.mic`, `rostrum.filtered` and `rostrum.vod` are silent.
  After a switch to a scene with VOD on, VOD carries it once and the mic nodes stay silent. The chat
  mic's and the send's properties are checked, and the send feeds only the chat mic.
- `mic_mute_keeps_clips`: mic mute takes the voice off the chat mic, `rostrum.mic` and filtered;
  the clip stays on the chat mic.
- `panic_silences_chat`: panic silences the chat mic, the call app on it, the mic nodes and the
  Stream Mix. Releasing panic brings voice and clip back to the app.
- `panic_then_unmute`: after panic, unmuting the mic brings voice and clip back on the chat mic
  within 50 ms of each other (measured: the same 5 ms step).
- `capture_app_moves_to_chatmic_and_back` (Studio Voice on): the app moves to the chat mic. The
  live chat toggle takes the clip off and puts it back without changing the app's target. Chat off
  live, then saved, keeps the app there while another saved scene still chats, and so does
  switching to that scene. Once no scene chats, the app ends on filtered and the chat mic goes.
  The registry must show filtered linked into the app before the chat mic was removed, and no link
  from the raw mic into the app or filtered. The log must show the move before the removal, and
  the recording may go silent only for one handoff (150 ms).
- `filters_toggle_keeps_apps_on_chatmic`: Studio Voice off, on, failed and back. Each time
  filtered is fed by one path, the app keeps its chat mic target and hears voice and clip, and
  the monitor sees nothing but the chat mic linked into it.
- `scene_switch` (Studio Voice off): scenes without chat, or with chat muted, take the clip off the
  chat mic. The app stays on the same chat mic node and the Stream Mix keeps the clip.
- `wireplumber_restart`: an app on the chat mic is back on it after each of two WirePlumber
  restarts. Afterwards, with chat off everywhere, it still goes to filtered before the chat mic is
  removed, never through the raw mic (the same registry and log checks). A starting WirePlumber
  rebuilds the ports of the fake mic, filtered and the chat mic, which drops their links. Rostrum
  links its own again and the test links the voice feed again. While filtered is not linked into
  the chat mic, Rostrum counts the chat mic as not in use. The app was already on it, so the log
  must not send it to the raw mic during a restart. The registry is not used for that check: WirePlumber
  can link the app to the default source itself.
- `pipewire_restart`: PipeWire and WirePlumber are stopped and started again, and Rostrum
  reconnects once the test asks. The chat mic comes back under a new serial, the call app is moved
  onto it, and the app hears the voice and the clip.
- `chat_off_everywhere` (Studio Voice off): an app on the default source and one whose target is
  the mic (set in the default metadata) both move to the chat mic. Once no scene chats, the first
  has no target and the second its old one, both record only the mic, and the log shows both moved
  before the chat mic was removed.
- `missing_mic_clips_still_reach_chat`: with the saved mic missing the clip reaches the chat mic.
  An app on it stays there, hearing the clip, while the mic is unplugged, gets the voice back when
  the mic returns, and is moved only once.
- `no_dont_flags`: no Rostrum node carries `node.dont-*`, only a running meter does. The app's
  only default-metadata entry is `target.object`. Both exported rule fragments hold the rule and no
  `dont-` flag, and nothing new appears under the WirePlumber configuration. The meter comes from
  a separate `--meter` driver, which has an engine of its own with the mix off and would point the
  app off the chat mic, so the app starts after the meter has stopped.

Graphtest gains `save=1` on `--control-file`. It saves the live scene over the current saved scene,
as Save does in the app. Without it no saved scene could lose its chat bus during a run, since
auto-save is off. With the chat send also linked into `rostrum.mic`, `clip_reaches_chat_once`
fails on audio leaking into `rostrum.mic`. With the chat mic left unmuted on panic,
`panic_silences_chat` fails on the app hearing the clip. With the hold before removing the chat mic
skipped, the capture-app case fails on the order of events.

## Manual confirmation (2026-10-04)

The user confirmed a fresh OBS recording on the installed normal x86_64 build:
Brave playing YouTube was assigned to Desktop; Both included it in the recording,
Headphones Only excluded it, and returning to Both restored it. Headphone playback
continued throughout. The running binary was verified against the installed build
(SHA-256 `3640059d24b1d41e173733d19b5dc0922a7f3ef71b2adc7899eab9a14b6b1fe9`),
with one Rostrum instance. Read-only inspection identified OBS's capture as
`rostrum.stream.monitor`, not the headphones/default monitor. This is a user-reported
desktop/OBS confirmation of live isolation, not an AppImage or broad hardware test.
The prior AppImage did not include the registry-removal fix.

## Limits

The original three scenarios are focused engine/policy integration checks, not end-to-end UI, OBS,
PulseAudio compatibility, ALSA/Bluetooth hardware, permission-portal, DSP, latency,
performance or subjective quality tests. Persistence coverage reads saved device
and fallback settings; it does not exercise the UI saving them. Live Desktop destination
changes use the engine API, not the QML control; Game's original destination check
still uses a driver restart. Observations check settled
routing and short capture windows; they do not prove zero transient leakage at
every sample during hotplug or arbitrary startup races. Fresh sessions have no
third-party audio processors or restored user policy. No guarantee is made for
other WirePlumber profiles or distributions until exercised there.
