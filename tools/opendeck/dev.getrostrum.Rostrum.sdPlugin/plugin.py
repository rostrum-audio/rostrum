#!/usr/bin/env python3
"""OpenAction client; only Python's standard library and local Rostrum controls."""
import argparse
import asyncio
import base64
import hashlib
import inspect
import json
import math
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import time
from xml.etree import ElementTree

_PLUGIN_DIR = Path(__file__).resolve().parent
if str(_PLUGIN_DIR) not in sys.path:
    sys.path.insert(0, str(_PLUGIN_DIR))
from dbus_client import DBusError, SessionBus, decode_body

SERVICE = 'dev.getrostrum.Rostrum'
IFACE = SERVICE + '1'
OBJECT = '/dev/getrostrum/Rostrum/Control'
PREFIX = SERVICE + '.'
BUS_SERVICE = 'org.freedesktop.DBus'
BUS_PATH = '/org/freedesktop/DBus'
BUS_IFACE = 'org.freedesktop.DBus'
PROPS_IFACE = 'org.freedesktop.DBus.Properties'
INTROSPECT_IFACE = 'org.freedesktop.DBus.Introspectable'
_NAME_OWNER_MATCH = (
    "type='signal',sender='org.freedesktop.DBus',path='/org/freedesktop/DBus',"
    "interface='org.freedesktop.DBus',member='NameOwnerChanged',arg0='dev.getrostrum.Rostrum'"
)
_PROPS_MATCH = (
    "type='signal',interface='org.freedesktop.DBus.Properties',member='PropertiesChanged',"
    "path='/dev/getrostrum/Rostrum/Control',arg0='dev.getrostrum.Rostrum1'"
)
# Rostrum's change signals: each carries every row of its list method, in the same shape.
ROW_SIGNALS = {'BusLevelsChanged': ('levels', 'a(ssddbs)'), 'BusChatChanged': ('chat', 'a(sbbd)')}
_ROW_MATCHES = tuple(
    "type='signal',interface='dev.getrostrum.Rostrum1',member='%s',path='/dev/getrostrum/Rostrum/Control'"
    % member for member in ROW_SIGNALS)
_LIST_METHODS = frozenset({'ListBuses', 'ListScenes'})
# Connecting covers the socket and SASL; every later call has its own 2 s reply timeout.
BUS_CONNECT_TIMEOUT = 2.0
# CLI mode tries the session bus again this often, so one lost connection is not permanent.
BUS_RETRY_SECONDS = 5.0
UNKNOWN_METHOD = 'org.freedesktop.DBus.Error.UnknownMethod'
# A held volume key repeats after REPEAT_DELAY, then every REPEAT_INTERVAL after each reply.
REPEAT_DELAY = 0.4
REPEAT_INTERVAL = 0.15


class Unavailable(Exception):
    pass


class NoSuchBus(ValueError):
    """Rostrum refused the call because the bus is not in the live scene."""


class Unsupported(Unavailable):
    """Rostrum answered, but has no such method: it predates the key that needs it."""


class CommandMissing(Unavailable):
    pass


class Controls:
    def __init__(self, run=subprocess.run, executable=None, bus_factory=None):
        self.run = run
        self.executable = executable or shutil.which('rostrum') or str(Path.home() / '.local/bin/rostrum')
        self.bus_factory = bus_factory or SessionBus.connect
        self.bus = None
        self.owner = None
        self.cli_only = False
        self.props = {}
        # ListBusLevels on this owner: None until asked, then True, or False on an older Rostrum.
        self.levels = None
        # ListBusChat likewise: False on a Rostrum from before voice chat, which has no chat side.
        self.chat = None
        # BusLevelsChanged and BusChatChanged on this owner: None until its introspection shows
        # Rostrum1, then True, or False on a Rostrum from before them, which is listed every poll.
        self.signals = None
        # The latest rows of each list, 'levels' and 'chat', from a list call or a signal.
        self.rows = {}
        self.on_properties = None
        self.on_owner = None
        self.on_rows = None
        self._closed = False
        self._tasks = set()
        self._retry_at = float('-inf')
        # One dict per GetAll in flight: changes signalled while it waits, which are newer.
        self._newer_than_get_all = []
        # One dict per list call in flight: rows signalled while it waits, which win likewise.
        self._newer_than_list = []
        # A new owner's forced poll can overlap the regular one; introspect once between them.
        self._probe_lock = asyncio.Lock()

    def command(self, args):
        try:
            return self.run(args, capture_output=True, text=True, timeout=2)
        except FileNotFoundError as error:
            raise CommandMissing() from error
        except (OSError, subprocess.TimeoutExpired) as error:
            raise Unavailable() from error

    async def ensure_bus(self):
        if self._closed or self.bus is not None:
            return
        # CLI mode is a fallback, not a verdict: try the bus again now and then.
        if self.cli_only and time.monotonic() < self._retry_at:
            return
        bus = None
        try:
            bus = await asyncio.wait_for(self.bus_factory(), BUS_CONNECT_TIMEOUT)
            bus.on_signal = self._on_signal
            self.bus = bus
            # Before the owner lookup, so "no owner" on this bus reads as a quit, not CLI mode.
            self.cli_only = False
            await self._subscribe()
            await self._refresh_owner()
        except TimeoutError:
            # Connect or the first daemon call never answered. Lists may use the CLI.
            await self._abandon(bus)
        except (ConnectionError, OSError, ValueError, DBusError):
            await self._abandon(bus)

    async def close(self):
        if self._closed:
            return
        self._closed = True
        bus = self.bus
        self.bus = None
        self.owner = None
        self.props = {}
        self._forget_rows()
        if bus is not None:
            bus.on_signal = None
            await _await_close(bus)
        pending = [task for task in list(self._tasks) if not task.done()]
        if pending:
            await asyncio.gather(*pending, return_exceptions=True)

    async def call(self, method, signature='', *args, cli=None):
        await self.ensure_bus()
        if self.bus is not None and self.owner and not self.cli_only:
            try:
                return await self.bus.call(self.owner, OBJECT, IFACE, method, signature, *args)
            except DBusError as error:
                if error.name == IFACE + '.Error.NoSuchBus':
                    raise NoSuchBus(str(error)) from error
                if error.name.startswith(IFACE + '.Error.'):
                    raise ValueError(str(error)) from error
                if error.name == UNKNOWN_METHOD:
                    raise Unsupported() from error
                # Rostrum answered but cannot serve this yet: it claims its name before it
                # registers the Control object (UnknownObject), or it is leaving. The CLI
                # would reach the same instance over the same bus; the next poll retries.
                raise Unavailable() from error
            except TimeoutError as error:
                # asyncio.TimeoutError subclasses OSError. A lost reply may mean the
                # toggle already applied, and a hung instance would hang the CLI too.
                raise Unavailable() from error
            except OSError as error:
                # The connection itself is gone. Its properties would go stale, so drop
                # them; lists continue through the CLI. A toggle may already have applied.
                await self._abandon(self.bus)
                if method not in _LIST_METHODS:
                    raise Unavailable() from error
        if cli is None:
            raise Unavailable()
        # --no-start makes this safe even if the owner disappeared since the last poll.
        result = await asyncio.to_thread(self.command, [self.executable, '--no-start', *cli])
        if result.returncode == 2:
            raise Unavailable()
        if result.returncode == 1 and method not in _LIST_METHODS:
            raise ValueError(result.stderr)
        if result.returncode:
            # Older Rostrum installs do not know --no-start; never retry without it.
            raise Unavailable()
        return result.stdout

    async def snapshot(self, fresh=False):
        """The buses and scenes. With Rostrum's change signals, the rows come from them: only the
        first snapshot of an instance, or a `fresh` one, lists them. Scenes are listed every time."""
        await self.ensure_bus()
        # The bus is up and Rostrum is not on it. Do not query through the CLI either:
        # an absent owner is Unavailable, not a prompt to start an instance.
        if not self.cli_only and not self.owner:
            raise Unavailable()
        if not self.cli_only and self.signals is None:
            await self._probe_signals()
        buses = None
        if self.signals and not fresh and not self.cli_only:
            buses = self.bus_map()
        if buses is None:
            buses = await self._list_buses()
        scenes = await self.call('ListScenes', '', cli=['--list-scenes'])
        if not self.cli_only and self.owner and not self.props:
            # GetAll on NameOwnerChanged can beat the Control object's registration, and
            # Rostrum's first publish sends no PropertiesChanged. Load them once lists work.
            await self._load_props()
        return buses, _scene_list(scenes)

    def bus_map(self):
        """The buses from the latest rows of both lists, or None until both are known."""
        if 'levels' not in self.rows or 'chat' not in self.rows:
            return None
        return _bus_map(self.rows['levels'], self.rows['chat'])

    async def _list_buses(self):
        levels = chat = None
        if not self.cli_only and self.levels is not False:
            try:
                levels = await self._list_rows('ListBusLevels', 'levels')
                self.levels = True
            except Unsupported:
                self.levels = False
            except Unavailable:
                # A lost connection drops to CLI mode, where ListBuses still answers.
                if not self.cli_only:
                    raise
        if self.levels is False:
            self.chat = False
        elif levels is not None and not self.cli_only and self.chat is not False:
            try:
                chat = await self._list_rows('ListBusChat', 'chat')
                self.chat = True
            except Unsupported:
                self.chat = False
            except Unavailable:
                if not self.cli_only:
                    raise
        if levels is None:
            return _bus_map(await self.call('ListBuses', '', cli=['--list-buses']))
        return _bus_map(levels, chat)

    async def _list_rows(self, method, kind):
        """One list's rows. A signal of the same rows that comes while the call waits wins: it may
        be newer than the reply, and if it is older, Rostrum sends the newer rows within 50 ms."""
        owner = self.owner
        newer = {}
        self._newer_than_list.append(newer)
        try:
            reply = await self.call(method)
        finally:
            self._newer_than_list.remove(newer)
        rows = newer[kind] if kind in newer else list(reply[0] if isinstance(reply, tuple) else reply)
        if owner and self.owner == owner:
            self.rows[kind] = rows
        return rows

    async def _probe_signals(self):
        """Read once per instance whether Rostrum1 has the change signals."""
        async with self._probe_lock:
            if self.bus is None or not self.owner or self.signals is not None:
                return
            owner = self.owner
            try:
                body = await self.bus.call(owner, OBJECT, INTROSPECT_IFACE, 'Introspect')
            except (TimeoutError, OSError, DBusError, ValueError):
                return  # the next poll asks again
            if self.owner != owner:
                return
            found = _rostrum_signals(body[0] if body else '')
            # No Rostrum1 yet: Rostrum takes its name before it registers the Control object.
            if found is not None:
                self.signals = all(member in found for member in ROW_SIGNALS)

    def _forget_rows(self):
        # Rows and signals belong to one instance on one connection.
        self.signals = None
        self.rows = {}

    async def toggle(self, bus):
        action = {'stream': 'mute_stream', 'phones': 'mute_headphones'}.get(bus, 'mute_bus_' + bus)
        cli = ['--toggle-mic'] if bus == 'mic' else ['--action', action]
        await self.call('ToggleBusMuted', 's', bus, cli=cli)

    async def step(self, bus, side, delta):
        # No CLI equivalent: --set-volume is absolute and would flatten the two levels.
        result = await self.call('StepBusVolume', 'ssd', bus, side, float(delta))
        return float(result[0] if isinstance(result, (tuple, list)) else result)

    async def toggle_in_mix(self, bus, side):
        await self.call('ToggleBusInMix', 'ss', bus, side)

    async def panic(self):
        await self.trigger('panic_mute')

    async def trigger(self, action):
        await self.call('TriggerAction', 's', action, cli=['--action', action])

    async def scene(self, name):
        await self.call('SwitchScene', 's', name, cli=['--scene', name])

    async def press(self, action):
        # Holds have no CLI equivalent. A short-lived process would release them on exit.
        await self.call('PressAction', 's', action)

    async def release(self, action):
        # The CLI exposes no hold actions. D-Bus also releases holds when a caller exits.
        await self.call('ReleaseAction', 's', action)

    def _on_signal(self, message):
        # Runs on the bus reader. Decode and return; never raise, never block.
        if self._closed or self.bus is None:
            return
        try:
            if message.member == 'NameOwnerChanged':
                self._signal_owner(message)
            elif message.member == 'PropertiesChanged':
                self._signal_properties(message)
            elif message.member in ROW_SIGNALS:
                self._signal_rows(message)
        except Exception:
            return

    def _signal_owner(self, message):
        # Only the bus daemon announces owners; any client can send us a unicast lookalike.
        if message.sender != BUS_SERVICE or message.interface not in (None, BUS_IFACE):
            return
        name, old, new = decode_body(message.signature or 'sss', message.body)
        if name != SERVICE:
            return
        self._spawn(self._handle_owner(old, new))

    def _signal_properties(self, message):
        if message.path not in (None, OBJECT):
            return
        if not message.sender or not self.owner or message.sender != self.owner:
            return
        iface, changed, invalidated = decode_body(message.signature or 'sa{sv}as', message.body)
        if iface != IFACE or not isinstance(changed, dict):
            return
        if changed:
            self.props.update(changed)
            for newer in self._newer_than_get_all:
                newer.update(changed)
        if invalidated:
            self._spawn(self._load_props())
            return
        if changed:
            self._notify_properties()

    def _signal_rows(self, message):
        if message.path != OBJECT or message.interface != IFACE:
            return
        if not message.sender or not self.owner or message.sender != self.owner:
            return
        kind, signature = ROW_SIGNALS[message.member]
        if message.signature != signature:
            return
        rows, = decode_body(signature, message.body)
        rows = list(rows)
        self.rows[kind] = rows
        for newer in self._newer_than_list:
            newer[kind] = rows
        _notify(self.on_rows, self.rows)

    async def _subscribe(self):
        await self._daemon('Hello', '')
        await self._daemon('AddMatch', 's', _NAME_OWNER_MATCH)
        await self._daemon('AddMatch', 's', _PROPS_MATCH)
        # Before any list call, so no change can fall between a list's reply and the first signal.
        for rule in _ROW_MATCHES:
            await self._daemon('AddMatch', 's', rule)

    async def _refresh_owner(self):
        try:
            body = await self._daemon('GetNameOwner', 's', SERVICE)
        except DBusError as error:
            if error.name == 'org.freedesktop.DBus.Error.NameHasNoOwner':
                await self._handle_owner(self.owner or '', '')
                return
            raise
        owner = body[0] if body else ''
        await self._handle_owner(self.owner or '', owner)

    async def _handle_owner(self, _old, new):
        # `_old` is NameOwnerChanged's previous unique name. Availability follows `new`.
        if self._closed:
            return
        try:
            owner = new if isinstance(new, str) and new.startswith(':') else None
            if owner is not None and owner == self.owner:
                return
            self.owner = owner
            self.props = {}
            self.levels = None  # a new instance may be newer or older
            self.chat = None
            self._forget_rows()
            if self._closed:
                return
            if self.owner is None:
                self._notify_owner()
                return
            await self._load_props()
            if not self._closed:
                self._notify_owner()
        except Exception:
            return

    def _spawn(self, coro):
        # The reader only holds a weak reference to tasks it creates. Keep one here.
        try:
            task = asyncio.get_running_loop().create_task(coro)
        except RuntimeError:
            coro.close()
            return None
        self._tasks.add(task)
        task.add_done_callback(self._tasks.discard)
        return task

    async def _load_props(self):
        if self.bus is None or not self.owner or self._closed:
            return
        owner = self.owner
        # The reader can dispatch a change sent after the reply before this resumes.
        newer = {}
        self._newer_than_get_all.append(newer)
        try:
            body = await self.bus.call(owner, OBJECT, PROPS_IFACE, 'GetAll', 's', IFACE)
        except TimeoutError:
            return
        except (OSError, DBusError, ValueError):
            return
        finally:
            self._newer_than_get_all.remove(newer)
        if self.owner != owner:
            return
        props = body[0] if body else {}
        if isinstance(props, dict):
            self.props = {**props, **newer}
            self._notify_properties()

    async def _daemon(self, member, signature, *args):
        return await self.bus.call(BUS_SERVICE, BUS_PATH, BUS_IFACE, member, signature, *args)

    async def _abandon(self, bus):
        self.cli_only = True
        self._retry_at = time.monotonic() + BUS_RETRY_SECONDS
        self.bus = None
        self.owner = None
        self.props = {}
        self._forget_rows()
        if bus is None:
            return
        bus.on_signal = None
        await _await_close(bus)

    def _notify_owner(self):
        _notify(self.on_owner, self.owner)

    def _notify_properties(self):
        _notify(self.on_properties, self.props)


def _notify(callback, value):
    if callback is None:
        return
    try:
        callback(value)
    except Exception:
        return


async def _await_close(bus):
    close = getattr(bus, 'close', None)
    if close is None:
        return
    try:
        result = close()
        if inspect.isawaitable(result):
            await result
    except TimeoutError:
        pass
    except OSError:
        pass


def _bus_map(payload, chat=None):
    if isinstance(payload, str):
        rows = []
        for line in payload.splitlines():
            if not line:
                continue
            bus_id, _level, muted, name = line.split('\t', 3)
            rows.append((bus_id, name, 0.0, muted == 'muted'))
    else:
        rows = payload[0] if isinstance(payload, tuple) else payload
    buses = {}
    for row in rows:
        if len(row) == 6:
            # ListBusLevels: (id, name, stream, phones, muted, destination).
            buses[row[0]] = {'id': row[0], 'name': row[1], 'muted': bool(row[4]), 'stream': float(row[2]),
                             'phones': float(row[3]), 'destination': row[5]}
        else:
            buses[row[0]] = {'id': row[0], 'name': row[1], 'muted': bool(row[3])}
    for row in chat or ():
        # ListBusChat: (id, set up, switched off, level), for the buses that may send to chat.
        if row[0] in buses:
            buses[row[0]]['chat'] = {'on': bool(row[1]), 'muted': bool(row[2]), 'level': float(row[3])}
    return buses


def _rostrum_signals(xml):
    """The signal names of Rostrum1 in an Introspect reply, or None when it has no Rostrum1."""
    try:
        root = ElementTree.fromstring(xml)
    except (ElementTree.ParseError, TypeError, ValueError):
        return None
    for interface in root.iter('interface'):
        if interface.get('name') == IFACE:
            return {signal.get('name') for signal in interface.iter('signal')}
    return None


def _side(settings):
    """The key's side: 'stream', 'phones', 'chat' or 'both'. Keys saved by 1.3.0 have none: both."""
    side = settings.get('side')
    return side if isinstance(side, str) and side in ('stream', 'phones', 'chat', 'both') else 'both'


def _step_setting(settings):
    """The key's step in percent of fader travel: 1-25, 5 when unset or not a number."""
    step = settings.get('step')
    if isinstance(step, bool) or not isinstance(step, (int, float)) or not math.isfinite(step):
        return 5
    # Halves round up, as the inspector's Math.round does (Python's round() goes to even).
    return min(25, max(1, math.floor(step + 0.5)))


def _one_level_side_ok(bus_id, side):
    """Whether a key with this side may act on a one-level bus (the mic or a master).

    A side key changes its own side only: the Stream master is all of the stream and the Headphones
    master all of what you hear, so each takes its own side. The mic, or a master with the other
    side, would change both or the wrong one.
    """
    return side == 'both' or (bus_id in ('stream', 'phones') and side == bus_id)


def _percent(level):
    return round(level * 100)


def _scene_list(payload):
    if isinstance(payload, str):
        return payload.splitlines()
    names = payload[0] if isinstance(payload, tuple) else payload
    return list(names)


class Feedback:
    """Short local cues, pinned to headphones; no default-output fallback."""
    def __init__(self):
        self.process = None
        self.started = 0

    def play(self, muted, volume=50):
        self.close()  # Fast repeated presses never overlap or queue old feedback.
        if isinstance(volume, bool) or not isinstance(volume, (int, float)) or not math.isfinite(volume):
            volume = 50
        gain = (max(0, min(100, volume)) / 100) ** 2
        if gain == 0:
            return
        player = shutil.which('pw-play')
        if not player:
            return
        sound = Path(__file__).resolve().parent / 'sounds' / ('mic-muted.wav' if muted else 'mic-live.wav')
        properties = json.dumps({'application.name': 'Rostrum',
                                 'node.name': 'rostrum.opendeck-feedback',
                                 'node.dont-move': True, 'node.dont-fallback': True,
                                 'node.dont-reconnect': True})
        try:
            self.process = subprocess.Popen(
                [player, '--target', 'rostrum.phones', '--latency', '30ms', '--volume', str(gain),
                 '--properties', properties, str(sound)],
                stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            self.started = time.monotonic()
        except OSError:
            self.process = None  # Feedback failure must never break mic control.

    def reap(self):
        if self.process and (self.process.poll() is not None or time.monotonic() - self.started > 2):
            self.close()

    def close(self):
        if self.process:
            if self.process.poll() is None:
                self.process.kill()
            self.process.wait()
            self.process = None


class Plugin:
    def __init__(self, controls, send):
        self.controls, self.send = controls, send
        self.keys, self.held = {}, {}
        # Volume keys being held: context -> the task that repeats their step.
        self.stepping = {}
        # context -> lock held while that key's step call is out, so a quick re-press waits for it.
        self.step_locks = {}
        self.feedback, self.pending_feedback = Feedback(), set()
        self.buses, self.scenes = {}, []
        self.available = False
        self.last_poll = float('-inf')
        self._tasks = set()
        self._polled = False
        # Signals redraw every key. main assigns the same callbacks so the wiring stays visible.
        controls.on_properties = self._on_properties
        controls.on_owner = self._on_owner
        controls.on_rows = self._on_rows

    def _on_properties(self, _props):
        # GetAll during the first poll must not paint before lists and availability settle.
        if not self._polled:
            return
        self._render_all()

    def _on_rows(self, _rows):
        # A change signal: show the new rows now instead of at the next poll. Before the first
        # poll, wait for it, as for properties.
        if not self._polled:
            return
        buses = self.controls.bus_map()
        if buses is None:
            return
        self.buses = buses
        self._render_all()

    def _on_owner(self, owner):
        # Holds lived on the previous instance (Rostrum releases them when it quits, and a
        # new instance starts with none). Forget them; never press again on someone's behalf.
        self.held.clear()
        self.stepping.clear()
        if owner:
            # The forced poll paints. An early render would show the previous process's buses.
            if self._polled:
                self._schedule(self.poll(force=True))
            return
        # CLI mode has no owner. An empty owner there is not a quit.
        if getattr(self.controls, 'cli_only', False):
            return
        self.available = False
        self._render_all()

    def _schedule(self, coro):
        try:
            task = asyncio.get_running_loop().create_task(coro)
        except RuntimeError:
            coro.close()
            return None
        self._tasks.add(task)
        task.add_done_callback(self._tasks.discard)
        return task

    async def _invoke(self, func, *args):
        result = func(*args)
        if inspect.isawaitable(result):
            return await result
        return result

    def _props(self):
        props = getattr(self.controls, 'props', None)
        return props if isinstance(props, dict) else {}

    def _snapshot_available(self):
        """True when a returned list still belongs to a live owner, or to CLI-only mode.

        The mic-feedback fake has neither attribute; a snapshot that returned means it is up.
        """
        controls = self.controls
        if not hasattr(controls, 'owner') and not hasattr(controls, 'cli_only'):
            return True
        if getattr(controls, 'cli_only', False):
            return True
        return bool(getattr(controls, 'owner', None))

    def _props_fresh(self):
        # A live owner with properties is enough to act. Lists stay on the poll and the signals.
        return bool(getattr(self.controls, 'owner', None)) and bool(self._props())

    async def _ready(self):
        """Cheap presence check. Does not list buses or scenes."""
        controls = self.controls
        if not hasattr(controls, 'owner') and not hasattr(controls, 'cli_only'):
            return self.available
        ensure = getattr(controls, 'ensure_bus', None)
        if ensure is not None:
            await self._invoke(ensure)
        if getattr(controls, 'cli_only', False):
            return True
        return bool(getattr(controls, 'owner', None))

    async def poll(self, force=False):
        """Every second: list the scenes, and the buses unless Rostrum's signals keep them current.

        A forced poll (after a key is released, or for a new Rostrum) lists the buses too, so the
        mic cue never plays a state from before the press.
        """
        self.feedback.reap()
        now = time.monotonic()
        if not self.keys or (not force and now - self.last_poll < 1):
            return
        self.last_poll = now
        try:
            self.buses, self.scenes = await self._invoke(self.controls.snapshot, force)
            # A list that is still in flight after the owner leaves must not mark the deck live.
            self.available = self._snapshot_available()
        except (Unavailable, ValueError, SyntaxError, IndexError, TypeError):
            self.available = False
        # Start the interval after the query, too, if an unavailable service took time to answer.
        self.last_poll = time.monotonic()
        self._polled = True
        pending, self.pending_feedback = self.pending_feedback, set()
        for context in pending:
            key = self.keys.get(context)
            if (self.available and 'mic' in self.buses and key
                    and key['settings'].get('playSound', True) is not False):
                self.feedback.play(self.buses['mic']['muted'], key['settings'].get('soundVolume', 50))
        self._render_all()

    def _appearance(self, key, context=None):
        action, settings = key['action'], key['settings']
        props = self._props()
        if not self.available:
            return 0, 'Unavailable'
        if action == 'pushToTalk':
            # Holds need this process's own bus connection; the CLI has none.
            if getattr(self.controls, 'cli_only', False):
                return 0, 'Unavailable'
            if context not in self.held:
                return 0, 'Push to talk'
            # Panic or push to mute beat push to talk: held, yet the mic stays muted.
            if props.get('MicMuted') is True:
                return 0, 'Blocked'
            return 1, 'Talking'
        if action == 'panic':
            if 'Panic' in props:
                state = int(bool(props['Panic']))
                return state, 'Panic on' if state else 'Panic mute'
            return 0, 'Panic mute'
        if action == 'scene':
            name = settings.get('scene', '')
            if not name:
                return 0, 'Switch scene'
            current = props.get('CurrentScene')
            if name in self.scenes or current == name:
                return int(current == name), name
            return 0, 'Missing'
        if action == 'studioVoice':
            # MicFilters means switched on, not that the filters are running.
            if 'MicFilters' in props:
                state = int(bool(props['MicFilters']))
                return state, 'Voice on' if state else 'Voice off'
            return 0, 'Studio Voice'
        if action == 'mic':
            if 'MicMuted' in props:
                state = int(bool(props['MicMuted']))
                return state, 'Mic muted' if state else 'Mic live'
            bus = self.buses.get('mic')
            if bus:
                state = int(bool(bus['muted']))
                return state, 'Mic muted' if state else 'Mic live'
            return 0, 'Missing'
        if action in ('volumeDown', 'volumeUp'):
            return self._volume_view(key)[:2]
        if action == 'bus':
            side_mute = self._side_mute(settings)
            if side_mute is not None:
                return side_mute[:2]
        bus_id = settings.get('bus', '')
        bus = self.buses.get(bus_id)
        # StreamMuted drives the stream master. Other buses have no mute property.
        if bus_id == 'stream' and 'StreamMuted' in props:
            state = int(bool(props['StreamMuted']))
            name = bus['name'] if bus else 'Stream'
            return state, name + (' muted' if state else ' live')
        if bus:
            state = int(bool(bus['muted']))
            return state, bus['name'] + (' muted' if state else ' live')
        return 0, 'Missing' if bus_id else 'Toggle bus mute'

    def _volume_view(self, key):
        """(state, title, side to step) for a volume key; the side is None when a press cannot step."""
        settings = key['settings']
        # StepBusVolume has no command-line equivalent; --set-volume would flatten the two levels.
        if getattr(self.controls, 'cli_only', False):
            return 0, 'Unavailable', None
        bus_id = settings.get('bus', '')
        if not bus_id:
            return 0, 'Volume down' if key['action'] == 'volumeDown' else 'Volume up', None
        bus = self.buses.get(bus_id)
        if not bus:
            return 0, 'Missing', None
        if _side(settings) == 'chat' and self._chat_unavailable():
            return 0, 'Unavailable', None
        if 'stream' not in bus:
            return 0, 'Needs update', None  # this Rostrum has no ListBusLevels
        name, props = bus['name'], self._props()
        if _side(settings) == 'chat':
            return self._chat_volume_view(bus)
        if not bus['destination']:
            # The mic or a master: one level, moved as a whole.
            if not _one_level_side_ok(bus_id, _side(settings)):
                return 0, f'{name}\nBoth only', None
            muted = bus['muted']
            if bus_id == 'stream' and 'StreamMuted' in props:
                muted = props['StreamMuted']
            elif bus_id == 'mic' and 'MicMuted' in props:
                muted = props['MicMuted']
            return int(bool(muted)), f"{name}\n{_percent(bus['stream'])}%", 'both'
        side = _side(settings)
        if side != 'both' and props.get('PerMixLevels') is False:
            return 0, f'{name}\nOne level', None
        stream, phones = _percent(bus['stream']), _percent(bus['phones'])
        if side == 'stream':
            title = f'{name}\nStream {stream}%'
        elif side == 'phones':
            title = f'{name}\nMe {phones}%'
        else:
            title = f'{name}\n{stream}%' if stream == phones else f'{name}\nS{stream} Me{phones}'
        plays = not bus['muted'] and (side == 'both' or bus['destination'] in (side, 'both'))
        return int(not plays), title, side

    def _chat_unavailable(self):
        """Voice chat needs a Rostrum that lists it; an older one has no chat side at all."""
        return getattr(self.controls, 'chat', None) is False or getattr(self.controls, 'levels', None) is False

    def _chat_volume_view(self, bus):
        if 'chat' not in bus:
            return 0, f"{bus['name']}\nNo voice chat", None
        chat = bus['chat']
        on = chat['on'] and not chat['muted']
        return int(not on), f"{bus['name']}\nChat {_percent(chat['level'])}%", 'chat'

    def _side_mute(self, settings):
        """(state, title, pressable) for a bus key on one side, or None when it mutes the whole bus."""
        side = _side(settings)
        if side == 'both':
            return None
        # ToggleBusInMix has no command-line equivalent.
        if getattr(self.controls, 'cli_only', False):
            return 0, 'Unavailable', False
        bus_id = settings.get('bus', '')
        if not bus_id:
            return 0, 'Toggle bus mute', False
        bus = self.buses.get(bus_id)
        if not bus:
            return 0, 'Missing', False
        if side == 'chat' and self._chat_unavailable():
            return 0, 'Unavailable', False
        if 'destination' not in bus:
            return 0, 'Needs update', False  # this Rostrum has no ListBusLevels
        if side == 'chat':
            if 'chat' not in bus:
                return 0, f"{bus['name']}\nNo voice chat", False
            chat = bus['chat']
            on = chat['on'] and not chat['muted']
            return int(not on), f"{bus['name']}\n{'on' if on else 'off'} in chat", True
        if not bus['destination']:
            # The mic or a master: one level, no destination. Only a master on its own side mutes.
            if not _one_level_side_ok(bus_id, side):
                return 0, f"{bus['name']}\nBoth only", False
            return None
        plays = not bus['muted'] and bus['destination'] in (side, 'both')
        where = 'stream' if side == 'stream' else 'for me'
        return int(not plays), f"{bus['name']}\n{'on' if plays else 'off'} {where}", True

    def _alert(self, context):
        self.send({'event': 'showAlert', 'context': context})

    def _paint(self, context):
        key = self.keys.get(context)
        if key is None:
            return
        state, title = self._appearance(key, context)
        same_state = 'state' in key and key['state'] == state
        same_title = 'title' in key and key['title'] == title
        if same_state and same_title:
            return
        # One alert when a key becomes Unavailable or Blocked, not on every later redraw, and
        # none when it first appears that way: OpenDeck starting first is not a failed press.
        if title in ('Unavailable', 'Blocked') and 'title' in key and key['title'] != title:
            self._alert(context)
        if not same_state:
            key['state'] = state
            self.send({'event': 'setState', 'context': context, 'payload': {'state': state}})
        if not same_title:
            key['title'] = title
            self.send({'event': 'setTitle', 'context': context, 'payload': {'title': title, 'target': 0}})

    def _render_all(self):
        for context in list(self.keys):
            self._paint(context)

    async def render(self, context):
        self._paint(context)

    async def release(self, context):
        action = self.held.pop(context, None)
        # Rostrum keeps one flag per hold action, not a count: release only with the last key.
        if action and action not in self.held.values():
            try:
                await self._invoke(self.controls.release, action)
            except (Unavailable, ValueError):
                pass

    async def close(self):
        self.stepping.clear()
        for context in list(self.held):
            await self.release(context)
        self.pending_feedback.clear()
        self.feedback.close()
        for task in list(self._tasks):
            task.cancel()
        if self._tasks:
            await asyncio.gather(*self._tasks, return_exceptions=True)
        closer = getattr(self.controls, 'close', None)
        if closer is not None:
            try:
                await self._invoke(closer)
            except TimeoutError:
                pass
            except (Unavailable, OSError):
                pass

    def _register(self, event):
        """Remember the key an event names. False for another plugin's action, or none."""
        action = event.get('action', '')
        if not action.startswith(PREFIX):
            return False
        action = action.removeprefix(PREFIX)
        if action not in ('mic', 'panic', 'scene', 'bus', 'volumeDown', 'volumeUp', 'studioVoice', 'pushToTalk'):
            return False
        self.keys[event.get('context')] = {'action': action, 'settings': event.get('payload', {}).get('settings', {})}
        return True

    async def handle(self, event):
        kind, context = event.get('event'), event.get('context')
        payload = event.get('payload', {})
        if kind == 'keyDown' and context not in self.keys and self._register(event):
            # OpenDeck sends willAppear only to top-level keys when a deck connects, so a Multi
            # Action's child can be pressed first. Its press carries the action and settings; fetch
            # the lists willAppear would have, except for push to talk, which needs none and must
            # not wait.
            if self.keys[context]['action'] != 'pushToTalk':
                await self.poll()
        if kind == 'willAppear':
            if not self._register(event):
                return
            await self.poll()
            await self.render(context)
        elif kind == 'willDisappear':
            self.stepping.pop(context, None)
            lock = self.step_locks.get(context)
            if lock is not None and not lock.locked():
                del self.step_locks[context]
            self.pending_feedback.discard(context)
            self.keys.pop(context, None)
            await self.release(context)
        elif kind == 'keyUp':
            self.stepping.pop(context, None)
            await self.release(context)
            await self.poll(force=True)
        elif context in self.keys:
            if kind == 'didReceiveSettings':
                self.keys[context]['settings'] = payload.get('settings', {})
                await self.render(context)
            elif kind in ('sendToPlugin', 'propertyInspectorDidAppear'):
                await self.poll()
                self.send({'event': 'sendToPropertyInspector', 'action': PREFIX + self.keys[context]['action'],
                           'context': context, 'payload': {'available': self.available, 'scenes': self.scenes,
                                                         'buses': list(self.buses.values()),
                                                         'settings': self.keys[context]['settings']}})
            elif kind == 'keyDown':
                await self._key_down(context)

    async def _push_to_talk(self, context):
        # No poll first: a refresh before PressAction would clip the first syllable.
        if context in self.held:
            return
        if not await self._ready():
            self.available = False
            self._alert_if_still_down(context)
            self._paint(context)
            return
        if getattr(self.controls, 'cli_only', False):
            self._alert(context)  # never a mute toggle in place of a hold
            self._paint(context)
            return
        if 'push_to_talk' not in self.held.values():
            try:
                await self._invoke(self.controls.press, 'push_to_talk')
            except Unavailable:
                # The press may still run (a reply that timed out, a stalled Rostrum that
                # catches up). Treat the key as held so keyUp releases it on this connection.
                # If the press never ran, that release ends only the shared hold, the same as
                # any deck key's release.
                self.held[context] = 'push_to_talk'
                self.available = False
                self._alert_if_still_down(context)
                self._paint(context)
                return
            except ValueError:
                self._alert(context)
                self._paint(context)
                return
        # Rostrum publishes MicMuted before it replies, so the props already show the result.
        self.held[context] = 'push_to_talk'
        self.available = True
        self._paint(context)

    async def _volume(self, context):
        # No poll first, as for push to talk: the step runs on the levels Rostrum holds.
        if context in self.stepping:
            return
        if not await self._ready():
            self.available = False
            self._alert_if_still_down(context)
            self._paint(context)
            return
        # The repeat belongs to this Rostrum. A new one, even one that took the name straight
        # from it, gets no step the user did not press for.
        owner = getattr(self.controls, 'owner', None)
        if await self._step(context):
            self.stepping[context] = self._schedule(self._repeat(context, owner))

    async def _repeat(self, context, owner):
        # One step at a time: a slow reply delays the next step, and nothing queues behind it.
        task = asyncio.current_task()
        await asyncio.sleep(REPEAT_DELAY)
        while self.stepping.get(context) is task and await self._step(context, owner):
            await asyncio.sleep(REPEAT_INTERVAL)
        if self.stepping.get(context) is task:
            del self.stepping[context]

    async def _step(self, context, owner=None):
        """Step once. False when the key cannot step, the step failed (already alerted), the level
        is at the end of its travel, or (for a repeat) Rostrum is no longer `owner`."""
        lock = self.step_locks.setdefault(context, asyncio.Lock())
        async with lock:
            if owner is not None and getattr(self.controls, 'owner', None) != owner:
                return False
            return await self._step_once(context)

    async def _step_once(self, context):
        key = self.keys.get(context)
        if key is None:
            return False
        _, _, side = self._volume_view(key)
        if side is None:
            self._alert(context)
            self._paint(context)
            return False
        bus_id = key['settings']['bus']
        delta = _step_setting(key['settings']) / 100
        if key['action'] == 'volumeDown':
            delta = -delta
        before = self._level(bus_id, side)
        try:
            level = await self._invoke(self.controls.step, bus_id, side, delta)
        except Unsupported:
            self._alert(context)
            self._paint(context)
            return False
        except Unavailable:
            self.available = False
            self._alert_if_still_down(context)
            self._paint(context)
            return False
        except NoSuchBus:
            # The bus went away (a scene switch).
            self.buses.pop(bus_id, None)
            self._alert(context)
            self._paint(context)
            return False
        except ValueError:
            # Rostrum refused this step (one level per bus, for one). The bus is still there.
            self._alert(context)
            self._paint(context)
            return False
        self._store_level(bus_id, side, level)
        self.available = True
        self._render_all()
        # At 0% or the top nothing moved: stop repeating rather than send steps that change nothing.
        return before is None or abs(level - before) > 1e-9

    def _level(self, bus_id, side):
        """The cached level a step on this side reports back, or None when not known."""
        bus = self.buses.get(bus_id)
        if not bus or 'stream' not in bus:
            return None
        if side == 'chat':
            return bus.get('chat', {}).get('level')
        return bus['phones'] if side == 'phones' and bus['destination'] else bus['stream']

    def _store_level(self, bus_id, side, level):
        bus = self.buses.get(bus_id)
        if not bus or 'stream' not in bus:
            return
        if side == 'chat':
            if 'chat' in bus:
                bus['chat']['level'] = level
        elif not bus['destination']:
            bus['stream'] = bus['phones'] = level
        elif side == 'stream':
            bus['stream'] = level
        elif side == 'phones':
            bus['phones'] = level
        else:
            # Both: Headphones moved by what the Stream level actually moved.
            moved = level - bus['stream']
            bus['stream'] = level
            bus['phones'] = min(1.0, max(0.0, bus['phones'] + moved))

    async def _key_down(self, context):
        # Do not poll(force=True) here; keys act on the state signals already delivered.
        action = self.keys[context]['action']
        if action == 'pushToTalk':
            await self._push_to_talk(context)
            return
        if action in ('volumeDown', 'volumeUp'):
            await self._volume(context)
            return
        if not await self._ready():
            self.available = False
            self._alert_if_still_down(context)
            self._paint(context)
            return
        if not self._props_fresh():
            await self.poll()
            if not self.available:
                self._alert_if_still_down(context)
                self._paint(context)
                return
        key = self.keys[context]
        action, settings = key['action'], key['settings']
        props = self._props()
        acted = False
        try:
            if action == 'mic' and ('MicMuted' in props or 'mic' in self.buses):
                await self._invoke(self.controls.toggle, 'mic')
                self.pending_feedback.add(context)
                acted = True
            elif action == 'panic':
                await self._invoke(self.controls.panic)
                acted = True
            elif action == 'studioVoice':
                # Rostrum flips its own value; SetMicFilters(!cached) could undo a window change.
                await self._invoke(self.controls.trigger, 'toggle_mic_filters')
                acted = True
            elif action == 'scene' and settings.get('scene') in self.scenes:
                await self._invoke(self.controls.scene, settings['scene'])
                acted = True
            elif action == 'bus' and (side_mute := self._side_mute(settings)) is not None:
                if side_mute[2]:
                    await self._invoke(self.controls.toggle_in_mix, settings['bus'], _side(settings))
                    acted = True
            elif action == 'bus' and settings.get('bus') in self.buses:
                await self._invoke(self.controls.toggle, settings['bus'])
                acted = True
        except Unsupported:
            pass  # an older Rostrum took over between polls; the next poll shows Needs update
        except Unavailable:
            self.available = False
        except ValueError:
            # The choice can disappear between the snapshot and the command.
            if action == 'scene':
                self.scenes = [name for name in self.scenes if name != settings.get('scene')]
            elif action in ('bus', 'mic'):
                self.buses.pop('mic' if action == 'mic' else settings.get('bus'), None)
        if acted:
            # A press that ran means the service answered, even if an earlier poll latched Unavailable.
            self.available = True
        else:
            self._alert_if_still_down(context)
        self._paint(context)

    def _alert_if_still_down(self, context):
        """Alert a press that did not run. The Unavailable transition alerts inside _paint."""
        key = self.keys.get(context)
        if key is None:
            return
        if not self.available and key.get('title') != 'Unavailable':
            return
        self._alert(context)


class WebSocket:
    """Bounded RFC 6455 client; no listener, device access or third-party SDK."""
    def __init__(self, reader, writer):
        self.reader, self.writer = reader, writer

    @classmethod
    async def connect(cls, port):
        reader, writer = await asyncio.wait_for(asyncio.open_connection('127.0.0.1', port), 5)
        key = base64.b64encode(os.urandom(16)).decode()
        writer.write((f'GET / HTTP/1.1\r\nHost: 127.0.0.1:{port}\r\nUpgrade: websocket\r\n'
                      f'Connection: Upgrade\r\nSec-WebSocket-Key: {key}\r\nSec-WebSocket-Version: 13\r\n\r\n').encode())
        await writer.drain()
        header = (await asyncio.wait_for(reader.readuntil(b'\r\n\r\n'), 5)).decode('ascii')
        accept = base64.b64encode(hashlib.sha1((key + '258EAFA5-E914-47DA-95CA-C5AB0DC85B11').encode()).digest()).decode()
        fields = dict(line.split(':', 1) for line in header.split('\r\n')[1:] if ':' in line)
        if header.split()[1] != '101' or {k.lower(): v.strip() for k, v in fields.items()}.get('sec-websocket-accept') != accept:
            writer.close()
            raise ValueError('OpenDeck WebSocket handshake failed')
        return cls(reader, writer)

    def frame(self, opcode, data):
        mask = os.urandom(4)
        length = len(data)
        header = bytes([0x80 | opcode])
        if length < 126:
            header += bytes([0x80 | length])
        elif length <= 65535:
            header += b'\xfe' + struct.pack('!H', length)
        else:
            header += b'\xff' + struct.pack('!Q', length)
        self.writer.write(header + mask + bytes(value ^ mask[i % 4] for i, value in enumerate(data)))

    def send(self, message):
        self.frame(1, json.dumps(message).encode())

    async def receive(self):
        message = bytearray()
        while True:
            flags, length = await self.reader.readexactly(2)
            opcode = flags & 15
            if length & 128:
                raise ValueError('Server frame must not be masked')
            if length == 126:
                length = struct.unpack('!H', await self.reader.readexactly(2))[0]
            elif length == 127:
                length = struct.unpack('!Q', await self.reader.readexactly(8))[0]
            if length + len(message) > 1024 * 1024:
                raise ValueError('OpenDeck message too large')
            data = await self.reader.readexactly(length)
            if opcode == 8:
                self.frame(8, data)
                raise EOFError()
            if opcode == 9:
                self.frame(10, data)
                continue
            if opcode == 10:
                continue
            if opcode not in (0, 1):
                raise ValueError('Expected a text message')
            message.extend(data)
            if flags & 128:
                return json.loads(message)


async def main(args):
    socket = await WebSocket.connect(args.port)
    socket.send({'event': args.registerEvent, 'uuid': args.pluginUUID})
    controls = Controls()
    plugin = Plugin(controls, socket.send)
    controls.on_properties = plugin._on_properties
    controls.on_owner = plugin._on_owner
    controls.on_rows = plugin._on_rows
    receiving = asyncio.create_task(socket.receive())
    try:
        while True:
            done, _ = await asyncio.wait([receiving], timeout=0.1)
            # Control calls stay on this thread: sends and socket frames cannot interleave.
            if done:
                await plugin.handle(receiving.result())
                receiving = asyncio.create_task(socket.receive())
            await plugin.poll()
            await socket.writer.drain()
    finally:
        await plugin.close()
        receiving.cancel()
        socket.writer.close()
        await socket.writer.wait_closed()


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('-port', type=int, required=True)
    parser.add_argument('-pluginUUID', required=True)
    parser.add_argument('-registerEvent', required=True)
    parser.add_argument('-info', default='{}')
    try:
        asyncio.run(main(parser.parse_args()))
    except (OSError, EOFError, asyncio.IncompleteReadError, ValueError):
        raise SystemExit(2)
