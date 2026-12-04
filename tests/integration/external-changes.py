#!/usr/bin/env python3
"""Changes made outside Rostrum, in a private PipeWire session (#55).

1. Another mixer changes one of Rostrum's nodes within a second of Rostrum's own write to it.
   Rostrum puts the scene's value back within about a second, without any further graph event.
2. MicDeviceMuted follows the mute of the mic Rostrum captures, and is false once that mic is gone.
"""
import importlib.util
from pathlib import Path
import signal
import sys
import time
import uuid

spec = importlib.util.spec_from_file_location("safety", Path(__file__).with_name("audio-safety.py"))
safety = importlib.util.module_from_spec(spec)
spec.loader.exec_module(safety)
Failure = safety.Failure

MIC = "test.saved-mic"
# Rostrum resends at most once a second; the outside change must land inside that second.
RESEND_MS = 1000
# How long nothing may touch PipeWire after the outside change. A pw-dump or pw-cli that comes and
# goes is a registry event, which makes Rostrum look again by itself; another mixer such as
# pavucontrol stays connected and sends nothing more.
QUIET_S = 2.5
ATTEMPTS = 5


def props(s, name):
    """(channelVolumes, mute) from the node's Props, or None while unknown."""
    node = s.node(s.graph(), name)
    for p in node["info"].get("params", {}).get("Props", []) if node else []:
        if isinstance(p, dict) and "channelVolumes" in p and "mute" in p:
            return list(p["channelVolumes"]), p["mute"]
    return None


def node_id(s, name):
    node = s.node(s.graph(), name)
    if not node:
        raise Failure(f"Missing {name}")
    return node["id"]


class Driver:
    def __init__(self, s):
        self.s = s
        self.request = 0
        self.control = s.root / f"control-{uuid.uuid4().hex}"
        self.control.write_text("")
        self.job = s.spawn([str(s.driver), "--headphones", "test.headphones", "--mic", MIC,
                            "--control-file", str(self.control)])
        self.log = next(log for child, log in s.processes if child is self.job)
        s.wait("Mix ready", lambda: "Mix ready." in self.text())

    def text(self):
        return self.log.read_text(errors="replace")

    def send(self, what):
        """Returns when the driver has applied it, which is when Rostrum writes to PipeWire."""
        self.request += 1
        temporary = self.control.with_suffix(".tmp")
        temporary.write_text(f"{self.request} {what}\n")
        temporary.replace(self.control)
        done = f"Control request {self.request}: {what}\n"
        self.s.wait(f"Rostrum applied {what}", lambda: done in self.text())
        return time.monotonic()


def outside_change(s, driver, request, wanted, change, describe):
    """Rostrum writes `wanted` (channelVolumes or None, mute) to rostrum.mic for `request`; another
    client then sets `change` within the second. Passes when rostrum.mic is back at `wanted` after
    QUIET_S, with nothing else touching PipeWire meanwhile."""
    for attempt in range(1, ATTEMPTS + 1):
        written = driver.send(request)
        s.wait(f"rostrum.mic after {request}", lambda: matches(props(s, "rostrum.mic"), wanted))
        s.command("pw-cli", "set-param", str(node_id(s, "rostrum.mic")), "Props", change)
        changed = time.monotonic()
        if (changed - written) * 1000 >= RESEND_MS - 200:
            # Too slow to land inside the second, where the old code already put the value back.
            # Undo the request so the next attempt is a fresh write.
            print(f"{describe}: attempt {attempt} landed {changed - written:.2f} s after Rostrum's write",
                  file=sys.stderr)
            driver.send(opposite(request))
            continue
        time.sleep(QUIET_S)
        now = props(s, "rostrum.mic")
        if not matches(now, wanted):
            raise Failure(f"{describe}: rostrum.mic is {now} {QUIET_S} s after an outside change made "
                          f"{changed - written:.2f} s after Rostrum wrote {wanted}")
        print(f"{describe}: put back (outside change {changed - written:.2f} s after Rostrum's write)",
              flush=True)
        return
    raise Failure(f"{describe}: could not land the outside change inside the second")


def opposite(request):
    key, value = request.split("=")
    return f"{key}={'0' if value == '1' else '1'}"


def matches(now, wanted):
    if now is None:
        return False
    volumes, mute = now
    want_volumes, want_mute = wanted
    return mute == want_mute and (want_volumes is None or
                                  all(abs(v - want_volumes) < 0.001 for v in volumes))


def main():
    for sig in safety.INTERRUPTS:
        signal.signal(sig, lambda signum, _: (_ for _ in ()).throw(Failure(f"Interrupted by {signum}")))
    s = safety.Session(Path(sys.argv[1]).resolve(strict=True))
    try:
        s.start()
        s.device("test.headphones")
        s.device(MIC, source=True)
        driver = Driver(s)
        s.wait("rostrum.mic Props", lambda: props(s, "rostrum.mic"))
        volumes = props(s, "rostrum.mic")[0]
        quiet = "{ channelVolumes: [ " + " ".join(["0.2"] * len(volumes)) + " ] }"

        # A mute and a level, each changed by another client right after Rostrum's own write.
        outside_change(s, driver, "mic-muted=1", (None, True), "{ mute: false }", "outside unmute")
        outside_change(s, driver, "mic-muted=0", (volumes[0], False), quiet, "outside level")
        print("PASS outside changes to Rostrum's nodes are put back inside the resend second", flush=True)

        # The mic device itself, muted the way pavucontrol or the desktop's mic-mute key does.
        def reported(state, count):
            line = f"Mic device muted: {state} ({MIC})\n"
            s.wait(f"MicDeviceMuted {state} ({count})", lambda: driver.text().count(line) >= count)

        if "Mic device muted:" in driver.text():
            raise Failure("MicDeviceMuted changed before the mic was muted")
        mic = str(node_id(s, MIC))
        s.command("pw-cli", "set-param", mic, "Props", "{ mute: true }")
        reported("yes", 1)
        s.command("pw-cli", "set-param", mic, "Props", "{ mute: false }")
        reported("no", 1)
        s.command("pw-cli", "set-param", mic, "Props", "{ mute: true }")
        reported("yes", 2)
        # Unplugged with no fallback: nothing reaches the stream, but the mic is missing, not muted.
        s.remove(MIC)
        s.wait("mic reported missing", lambda: "stream mic silent." in driver.text())
        s.wait("MicDeviceMuted false once the mic is gone",
               lambda: driver.text().count("Mic device muted: no") >= 2)
        if props(s, "rostrum.mic")[1] is not True:
            raise Failure("rostrum.mic is not muted while the mic is missing")
        print("PASS MicDeviceMuted follows the captured mic's own mute, and is false once it is gone",
              flush=True)
    finally:
        safety.cleanup_preserving_failure(s.close)
        safety.cleanup_preserving_failure(safety.close_sessions)


if __name__ == "__main__":
    main()
