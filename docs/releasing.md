# Releasing

A tag that starts with `v` runs [.github/workflows/release.yml](../.github/workflows/release.yml).
It builds the `official` preset (crash reports on, debug info, RNNoise compiled in), runs the tests, packages
`Rostrum-<version>-x86_64.AppImage`, starts the packaged app once offscreen, writes the update
feed and a checksum file, and publishes a GitHub release with all three.
Publishing waits for a separate runtime-only private-audio validation job. That job
checks out the build's exact source commit, including for moving branch test builds.

## Release from GitHub

Actions → **Prepare release** → **Run workflow** does steps 1, 2 and 4 below for you:

1. Enter the version (`0.2.0`, or `0.2.0-rc1` for a pre-release) and the release notes: one or
   two plain sentences, the same text step 4 puts in the tag. **Date** is optional: empty means
   today in New York time (America/New_York), whatever the hour.
2. Leave **Dry run** ticked the first time. The run checks the version (well formed, not older
   than the current one, no tag yet), sets it with `tools/release/set-version.py`, validates the
   metainfo, and shows the change in the run summary. Nothing is pushed.
3. Run it again with **Dry run** unticked. It commits "Release 0.2.0" to `main` if the version
   changed, pushes the annotated tag, and runs the **Release** workflow below for that tag.

The new metainfo entry is described by the release notes; edit it afterwards if the app stores
should say more. A final release moves the date of an existing entry (from a release candidate)
to the release date, and releases the changelog ([below](#the-changelog)).

**RELEASE_TOKEN.** `main` is protected, and the workflow's own token cannot push to it. Committing
a new version needs a repository secret named `RELEASE_TOKEN`: a
[fine-grained personal access token](https://github.com/settings/personal-access-tokens/new)
of a maintainer who may push to `main`, for `rostrum-audio/rostrum` only, with **Contents: Read and
write** and nothing else. Without it, set the version by hand (steps 1 and 2) and the button only
tags and publishes. Enter the metainfo entry's date in **Date** if it is not today in New York:
a different date counts as a change, and the run stops before tagging because it cannot commit it.
The tag itself is always pushed with the workflow's own token, so the
**Release** workflow runs once, called by Prepare release, not again for the tag push.

## Cut a release by hand

1. Set the version with the script Prepare release runs. Leave out `--date` for today.

   ```sh
   python3 tools/release/set-version.py --version 0.2.0 --notes "One or two plain sentences." --date YYYY-MM-DD
   ```

   It sets `project(rostrum VERSION 0.2.0 …)` in `CMakeLists.txt`, adds a
   `<release version="0.2.0" date="YYYY-MM-DD">` entry described by the notes at the top of
   `<releases>` in [data/dev.getrostrum.Rostrum.metainfo.xml](../data/dev.getrostrum.Rostrum.metainfo.xml),
   and releases [the changelog](#the-changelog).
2. Read the change. Edit the metainfo description if the app stores should say more, and the new
   changelog section if it needs it. `appstreamcli validate --no-net` must still pass.
3. Run the unit tests and the manual tests that match what changed
   ([manual-tests.md](manual-tests.md)), and merge to `main`.
4. Tag `main` with an annotated tag. Its message is the release notes: it becomes the GitHub
   release text and the `notes` the updater shows behind What's New. Plain text, no Markdown
   headings.

   ```sh
   git tag -a v0.2.0 -m "Scenes keep the order you give them, and the compact window stays on top."
   git push origin v0.2.0
   ```

5. Watch the **Release** workflow. It refuses a tag that does not match the CMake version or has
   no metainfo entry, and publishes nothing if a test or the AppImage check fails.
6. After it is published, work through [Check the release](#check-the-release).

### The changelog

Write entries in [CHANGELOG.md](../CHANGELOG.md) under `## [Unreleased]` as changes land, in
Markdown under Added, Changed and Fixed. The release notes stay one or two plain sentences: the
metainfo, the tag and What's New show them as written.

For a final release, `set-version.py` turns that section into `## [0.2.0] - YYYY-MM-DD`, starts a
new empty `## [Unreleased]` above it and adds the version's compare link at the bottom. HTML
comments stay under Unreleased. If the section has no entries, the release notes become the
version's entry. A pre-release leaves the changelog alone, so its entries stay under Unreleased
until the final release. The script stops, changing nothing, if `CHANGELOG.md` has no Unreleased
section or no `[Unreleased]` compare link, or if a comment under Unreleased still says TODO.

**Test build.** Run the workflow by hand (Actions → Release → Run workflow) with the tag field
empty. It builds and checks the AppImage from the chosen branch and keeps it as a workflow
artifact, but publishes nothing and uploads no symbols. The exact-build unstripped
executable is retained separately as an authenticated Actions artifact.

**Pre-releases.** A tag with a suffix (`v0.2.0-rc1`) is published as a GitHub pre-release with the
AppImage and `SHA256SUMS`, but without `latest.json`. The CMake version stays `0.2.0`. The updater
never offers versions with a suffix, so nobody is moved onto a release candidate.

## What gets published

| File | What it is |
| --- | --- |
| `Rostrum-<version>-x86_64.AppImage` | The app. The updater picks the asset whose name ends in `-<arch>.AppImage`. |
| `latest.json` | The update feed, in the format in [privacy.md](privacy.md#feed-format), generated by `tools/appimage/make-feed.py` with the AppImage's SHA-256 and size. Its `date` is the New York calendar day (`America/New_York`), matching metainfo and the changelog, not the UTC day on the Actions runner. Not attached to pre-releases. |
| `SHA256SUMS` | Checksums, for people who download by hand. |

The packaging is `tools/appimage/build-appimage.sh`, which also runs locally on Ubuntu 26.04 with
the packages listed in the workflow:

```sh
cmake --preset official && cmake --build --preset official
tools/appimage/build-appimage.sh build-official 0.1.0 dist
```

It uses pinned releases of [linuxdeploy](https://github.com/linuxdeploy/linuxdeploy) and its Qt
plugin and checks their SHA-256 before running them. It bundles Qt, KDE Frameworks, Kirigami, the
QML modules the app imports, the `org.kde.desktop` style, the X11, Wayland and offscreen platform
plugins and the SVG icon engine. It also bundles Breeze as the fallback icon theme, with its
copyright notice: a clean non-Plasma runtime otherwise renders without theme icons. Install
`breeze-icon-theme` in the builder. Both light and dark themes are included because they
cross-link icons; eight dangling HiDPI aliases for absent upstream animation/emote directories
are removed from the packaged copy. Other broken icon links fail packaging. System themes can
still take precedence.
linuxdeploy's exclude list leaves PipeWire's client library, OpenGL, fontconfig and HarfBuzz
to the system. These are explicit host requirements; a minimal image may not have them.
`libpipewire` must match the system's PipeWire modules.

The AppImage launcher is kept in
[`tools/appimage/runtime/`](../tools/appimage/runtime/) as a compressed copy of the
verified upstream executable. Packaging unpacks it and checks the existing checksum
in the runtime licence record; it does not depend on upstream's moving `continuous`
download. The packaged launcher's build ID and code hash must still match that record.

The mic filter plugin (`usr/lib/rostrum/librostrum-dsp.so`) is the exception to bundling: the
host's PipeWire daemon loads it into its own process, from a copy outside the AppImage, so it can
use nothing the AppImage carries. The `official` preset compiles RNNoise into it
(`ROSTRUM_RNNOISE=bundled`), and the script fails if the plugin is missing or needs anything
besides libc and libm. RNNoise's BSD licence ships as `usr/share/licenses/rostrum/RNNoise-COPYING`.

The x86_64 AppImage was built and functionally checked in Ubuntu 26.04 containers with glibc
2.43, PipeWire 1.6.2 and WirePlumber 0.5.13. Its bundled ELF libraries reference glibc symbols
through 2.43, so older glibc is unsupported. This is not a claim that every distribution with
glibc 2.43 works. Other distributions, hardware audio, and desktop integration still need manual
release testing. The code requires PipeWire 1.4+ and WirePlumber 0.5+. Only 1.6.2/0.5.13 was exercised for this
artifact. No host Qt/KDE or development packages are needed. There is no aarch64 build.

On Ubuntu 26.04, the clean runtime used these host packages (plus their runtime dependencies):
`pipewire-bin wireplumber dbus libgl1 libegl1 libopengl0 libfontconfig1 libharfbuzz0b
fonts-dejavu-core libxkbcommon0 libxcb-cursor0 libsm6 libice6`. In particular `libgl1` does not supply
`libOpenGL.so.0`; `libopengl0` is required. A working desktop needs X11 or Wayland and a usable
font/theme/rendering environment. Normal mounted execution needs working FUSE support; the
extract-and-run path below does not. Building on an older base would require matching Qt/KDE
builds and separate validation.

### Local launch and runtime validation

```sh
chmod +x Rostrum-0.1.0-x86_64.AppImage
./Rostrum-0.1.0-x86_64.AppImage
# If FUSE is unavailable:
./Rostrum-0.1.0-x86_64.AppImage --appimage-extract-and-run
```

Quit an existing Rostrum instance from its tray/menu before trying the AppImage against your
normal audio session. Closing its window may only hide it. A second launch shares the single
instance D-Bus name and can activate the old copy instead of testing the AppImage. Both builds
use the same settings/scenes/routing directories. To avoid changing them during exploratory
testing, use the container check below; merely changing XDG directories does **not** isolate audio.
To return to the installed build, quit the AppImage and start `~/.local/bin/rostrum`.

`tools/appimage/validate-runtime.py` runs the actual AppImage with fake devices and deterministic
signals, reusing the fail-closed isolation and supervised cleanup in
[the audio suite](../tests/integration/README.md). Run it in a fresh Ubuntu 26.04 runtime container
with the packages above, Python 3.9+ and `xvfb` for the X11 smoke check, and mount only the repository read-only and an artifact/
report directory. Do not mount host homes, D-Bus or audio sockets. After package installation,
disconnect its external network for local validation. No development, Qt or QML packages should
be present (`dpkg-query -W -f '${Package}\n'`); the CI runtime job enforces this.
The validator disables public update checks and crash uploads before the first wizard launch;
update checks are enabled only after selecting its loopback fixture feed.

```sh
python3 -B tools/appimage/validate-runtime.py \
  /absolute/path/Rostrum-0.1.0-x86_64.AppImage --reports /absolute/path/runtime-check --x11
```

Coverage: the shipped OBS/readiness page renders offscreen from private completed setup state;
this is a packaged QML/resource check, not interactive readiness or live OBS verification.
The first-start wizard renders to a PNG offscreen and through X11/xcb with a private Xvfb
server/software rendering (when `--x11` is given; CI requires it); a saved completed setup creates the actual mix
and links to a fake output; one packaged instance and one playback source survive four live
Both → Headphones Only → Both cycles plus Stream Only transitions via private saved scenes and
the packaged CLI (12 live changes total). Both requires 440 Hz delivery to both headphone and
Stream Mix channels. Headphones Only requires headphone delivery, every Desktop → Stream link
to disappear and both stream channels below RMS 0.00001; Stream Only checks the converse.
Silence is checked only after positive delivery at the intended destination. The host daemon maps
the stable DSP copy; 440 Hz reaches both Filtered Mic and Rostrum Mic before,
during and after a real capture client's low-latency request, with a positive
fake-hardware capture in each phase. PipeWire negotiates the quantum normally;
the validator does not force one or relax its existing signal thresholds.
A live 20 Hz input is attenuated below RMS 0.001 by the rumble filter while a nonzero 20 Hz
output and active routes are required (silence cannot pass); the RNNoise chain
loads. Loopback HTTP fixtures exercise feed handling, rejection of a bad checksum without
replacing the image, and successful verified replacement with executable permissions. That
replacement is fixture data and is never launched. Official unit tests also cover generated-feed
parsing, architecture selection, invalid URLs and prereleases. Reports and wizard screenshots
contain only fake private-session data. Handled interruption/failure triggers supervised cleanup;
the audio suite documents its kernel and SIGKILL limits.

Limits: wizard rendering is a launch check, **not** interactive setup completion. Mix creation
uses saved setup state. Live destination changes use scene switching, not automated clicks on the
Mixer destination selector. Assertions inspect settled routing and short capture windows; they
do not establish zero transient leakage at every sample during a switch. The separate manual OBS
confirmations below and in the audio suite are user-reported desktop checks. The special private
WirePlumber profile has a test name, so Rostrum's
UI can warn that the session manager is not WirePlumber; the private graph still uses its real
policy. The automated validator does not cover voice quality, real OBS, hardware, FUSE-mounted
launch, GPU, tray, shortcuts, Wayland windows, or update restart. Platform plugin presence is checked during packaging;
physical desktop behavior must be checked separately. Theme icons were visually checked in the
Xvfb wizard; Qt's offscreen platform alone does not search system icon directories. The earlier
20-run audio campaigns predate the registry-removal routing fix and do not establish
stability of this AppImage. The fix has targeted live-destination regression checks and a manual
normal-build OBS confirmation; the packaged check above covers its destination changes separately.
The previous AppImage also passed this private scene-switch sequence, so this packaged check is
functional coverage, not a deterministic negative control for the registry ID-reuse defect. The
engine regression directly changes destinations and reproduced that defect before the fix.

### Check the release

The automated checks run fake devices in private sessions. They do not cover a real desktop,
OBS or audio hardware, so each release also gets these checks by hand.

1. Before tagging, smoke-test a test build's AppImage on a desktop:
   - Check it against its `SHA256SUMS`. Quit the installed Rostrum through tray **Quit**, start
     the AppImage, and confirm that it is the Rostrum running. Existing settings and scenes are
     there.
   - Make a short OBS recording. The mic is continuous, and Rostrum's mic mute removes it. A bus
     switched Both → Headphones Only → Both is audible, then absent, then audible on the
     recording, while the headphones keep playing it.
   - On the OBS page, readiness shows the captures as Verified, a Headphones Only bus as
     intentionally excluded, and Not verified once OBS is closed.
   - Tray **Quit** and starting it again keep the settings. Quit before returning to the
     installed build.
2. The tag builds the AppImage again, so the published file has new bytes. Passes on the test
   build are not passes on the release: repeat step 1 on the published AppImage.
3. Download the published AppImage, `SHA256SUMS` and `latest.json`, and check that
   `https://getrostrum.dev/releases/latest.json` redirects to the same feed.
4. Run manual test 14 (Updates) against the real feed with the previous release's AppImage.
5. Without a Sentry upload, download the unstripped executable before its Actions artifact
   expires ([below](#bundled-licenses-and-retained-symbols)).

What was checked for 0.1.0, artifact by artifact, is in git history:
`git log -- docs/release-plan-0.1.0.md`.

## Where the updater finds the feed

The update check reads `ROSTRUM_UPDATE_URL`, which defaults to
`https://getrostrum.dev/releases/latest.json`. The workflow does not publish to the website. Every
non-pre-release attaches `latest.json` to its GitHub release, and GitHub serves the one of the
release marked latest at:

```
https://github.com/rostrum-audio/rostrum/releases/latest/download/latest.json
```

The Release workflow marks a release latest only if no published final release has a higher
version (`tools/release/is-latest.py`, compared number by number, so 0.10.0 is above 0.9.0).
Pre-releases are never latest. A 0.4.1 published after 0.5.0 is not latest, so the feed stays on
0.5.0. The run's "Decide whether this release becomes latest" step prints the decision.

The website must serve that file at `/releases/latest.json`. The simplest way is a permanent
HTTPS redirect from `https://getrostrum.dev/releases/latest.json` to the GitHub URL above, set up
once. The updater follows HTTPS-to-HTTPS redirects (it refuses only a downgrade to HTTP), and the
AppImage URLs inside the feed point at the GitHub release, whose downloads redirect to GitHub's
file host the same way. Copying the file to the site on every release works too, but a redirect
cannot go stale.

We keep the default on getrostrum.dev rather than pointing builds straight at GitHub: the URL is
compiled into every build, so owning it lets the feed move later without stranding old copies, and
Settings names the host the check talks to. The trade-off is one more request (the site, then
GitHub) and a dependency on the site staying up. If the redirect or the GitHub feed fails,
installed copies report failed checks in Settings → Updates.

The updater can also read a GitHub "latest release" API response directly
(`https://api.github.com/repos/rostrum-audio/rostrum/releases/latest`), using GitHub's own SHA-256
`digest` for the asset. That works without `latest.json`, but the API is rate-limited per IP
address, so the static file is the better default.

## Crash report symbols

If the repository has a `SENTRY_AUTH_TOKEN` secret, the workflow uploads the unstripped
`rostrum` binary to Rostrum's Sentry project with a pinned, checksummed `sentry-cli` before
packaging. The stripped binary in the AppImage keeps the same `debug_id`, so reports from it get
function names and lines. Without the secret the step is skipped and the release still goes out;
symbols can be uploaded later by hand from the same build (see
[privacy.md](privacy.md#builds-and-testing)), though only from that exact binary. The token needs
the `project:releases` scope (or `project:write`) and nothing else. Keep it only in the repository
secrets.

## Bundled licenses and retained symbols

Packaging collects versioned provenance for the actual dependency ELF files by
matching installed-package build IDs. The statically linked AppImage launcher is
pinned to bytes with recorded upstream build evidence; its matched runtime/library
notices are included, and final launcher build ID/code are checked too. It retains existing copyright notices,
adds all referenced full common-license texts (including LGPL and its incorporated
GPL), and includes the pinned Sentry MIT and compiled-vendor notices. Header-only
integrations are inventoried too. Unknown provenance or missing notices fail the
build. The extracted final image is checked again before publication.

See [appimage-dependencies.md](appimage-dependencies.md) for corresponding-source
locations, exact-version retrieval and library replacement/relinking instructions.
The image contains that document and a generated version/source/notice-hash manifest
under `usr/share/licenses/rostrum/`. Distro copyright files come from the installed
packages' matched upstream sources; Sentry notices come from CMake's exact pinned
source archive. This completeness check does not replace a distribution-license
review or a commitment to preserve corresponding source availability.

Release always retains `rostrum-<full-source-sha>-unstripped` for 30 days, including when
Sentry upload succeeded (so a later packaging failure or Sentry-side loss still has a backup).
It contains the original executable with `.debug_info`, the matched license/source material and
`identity.json`: source SHA, ELF build ID, `.text` hash and both original/packaged file hashes.
Build ID **and code-section hash** must match between the original and the final extracted
packaged executable. A rebuild with similar source is not a substitute for these exact symbols.
The original is not placed in `dist/` and is never attached as a public release asset. Actions
artifact downloads require authentication; in a public repository this is not a confidential
storage ACL or a secret vault. Maintainers should download/archive the artifact before expiry.
No new token is configured and empty-Tag runs never upload to Sentry.

Offline checks (no application/audio launch):

```sh
python3 -B tests/test_appimage_audit.py
python3 tools/appimage/package-audit.py check path/to/squashfs-root
```

The focused tests reject missing Sentry/vendor/launcher notices, absent full LGPL/GPL texts,
empty notices, mismatched builds, changed code retaining an old build ID and an
already-stripped symbol binary. Release's existing runtime validation still checks
the newly packaged application in private audio sessions; no separate repeated
stability campaign is required for these license-only packaging changes.
