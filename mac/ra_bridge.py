#!/usr/bin/env python3
"""
PSP for xeRAbora bridge: PSP over USB  <->  xeRAbora client over UDP.

    PSP (pspforxerabora.prx) --USB--> usbhostfs_pc --TCP 127.0.0.1:10004--> this bridge
    this bridge --UDP 127.0.0.1:18194--> xeRAbora client --> retroachievements.org

The bridge speaks the xeRAbora wire protocol (protocol/PROTOCOL.md) for the PSP:
  RAP1 discovery, RAQ1 identify (hash from the PSP), RAG1 watch-list chunks,
  RA15 telemetry built from the PSP's SNAP frames, RAI1 once a second,
  and forwards RAU1 unlock notices back to the PSP.
"""
import argparse
import json
import socket
import urllib.request
import struct
import subprocess
import sys
import threading
import time
import queue

from lang import set_lang, tr

APP = "PSP for xeRAbora"

USB_HOST, USB_PORT = "127.0.0.1", 10004

# xeRAbora protocol constants (protocol/ra_watch.h, ra_snap.h)
RA_WATCH_MAGIC = 0x4C574152  # "RAWL"
RA_NODE_MAGIC = 0x324E4152   # "RAN2"
RA_HASH_MAGIC = 0x31484152   # "RAH1"
RA_SNAP_CHUNK_BYTES = 1472 - 191
RA_SNAP_PARTS = 9
RA_SNAP_MAX_BYTES = RA_SNAP_CHUNK_BYTES * RA_SNAP_PARTS

WL_CHUNK = 1024  # watch list bytes per USB frame (PSP receive ring is 4 KB)
CLIENT_PAGE = "http://127.0.0.1:18280/state"  # the xeRAbora client's page data (loopback only)


import os
BADGE_URL = os.environ.get("RA_BADGE_URL", "https://media.retroachievements.org/Badge/{}.png")
BADGE_SIZE = 48


LAST_STATE_ERROR = ""
_NO_PROXY = urllib.request.build_opener(urllib.request.ProxyHandler({}))  # loopback: never via a system proxy


def client_achievements():
    """Achievement list from the xeRAbora client's own page data (no API key needed)."""
    global LAST_STATE_ERROR
    import re
    global CLIENT_PAGE
    try:
        raw, err = None, None
        # 18280 is the client's port; it takes the next one if a second copy already holds it
        ports = [CLIENT_PAGE] + [f"http://127.0.0.1:{p}/state" for p in range(18280, 18286)
                                 if f":{p}/" not in CLIENT_PAGE]
        for url in ports:
            try:
                with _NO_PROXY.open(url, timeout=5) as r:
                    raw = r.read().decode("utf-8", "replace")
                if '"achievements"' in raw:
                    CLIENT_PAGE = url
                    break
            except OSError as e:
                err = e
        if raw is None:
            raise err or OSError("client page not reachable")
        try:
            state = json.loads(raw)
        except ValueError:
            # a C client under a comma-decimal locale writes 0,50 for 0.50; nan/inf are not JSON either
            fixed = re.sub(r'(":-?\d+),(\d+)(?=[,}\]])', r"\1.\2", raw)
            fixed = re.sub(r':\s*-?(nan|inf|NaN|Infinity)\b', ":null", fixed)
            state = json.loads(fixed)
        # the list sits inside "game" ({"game": {..., "achievements": [...]}}); collect
        # every "achievements" list wherever it is, so subsets count too
        achs, seen = [], set()

        def walk(node):
            if isinstance(node, dict):
                for k, v in node.items():
                    if k == "achievements" and isinstance(v, list):
                        for a in v:
                            if isinstance(a, dict) and "id" in a and a.get("id") not in seen:
                                seen.add(a.get("id"))
                                achs.append(a)
                    walk(v)
            elif isinstance(node, list):
                for v in node:
                    walk(v)
        walk(state)
        LAST_STATE_ERROR = "" if achs else "the client page lists no achievements (is the game loaded there?)"
        return achs
    except Exception as e:  # noqa: BLE001 - any failure: report it, never crash the bridge
        LAST_STATE_ERROR = f"{type(e).__name__}: {e}"
        return []


ACH_CACHE = {}


def refresh_cache():
    achs = client_achievements()
    if achs:
        ACH_CACHE.clear()
        for a in achs:
            ACH_CACHE[a.get("id")] = a
    return len(achs)


def achievement_info(ach_id):
    if ach_id not in ACH_CACHE:
        refresh_cache()
    info = ACH_CACHE.get(ach_id)
    if info is None:
        log(f"⚠️  No data on achievement {ach_id} from the xeRAbora client: {LAST_STATE_ERROR or 'not in its list'}")
        return {}
    return info


def decode_png(data):
    """PNG -> (w, h, RGB bytes), in plain Python: 8-bit greyscale / RGB /
    palette / alpha, not interlaced (what RetroAchievements badges are).
    Transparent pixels are laid over the card's dark background."""
    import zlib
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError("not a PNG")
    pos, idat, plte, trns = 8, b"", b"", b""
    w = h = depth = ctype = 0
    while pos < len(data):
        n, kind = struct.unpack_from(">I4s", data, pos)
        body = data[pos + 8: pos + 8 + n]
        pos += 12 + n
        if kind == b"IHDR":
            w, h, depth, ctype, _, _, interlace = struct.unpack(">IIBBBBB", body)
            if interlace:
                raise ValueError("interlaced PNG")
        elif kind == b"PLTE":
            plte = body
        elif kind == b"tRNS":
            trns = body
        elif kind == b"IDAT":
            idat += body
        elif kind == b"IEND":
            break
    chans = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}[ctype]
    if depth != 8 and not (ctype == 3 and depth in (1, 2, 4)):
        raise ValueError(f"PNG depth {depth}")
    raw = zlib.decompress(idat)
    bpp = max(1, chans * depth // 8)                  # bytes per pixel, for the filters
    stride = (w * chans * depth + 7) // 8
    prev = bytearray(stride)
    rows, i = [], 0
    for _ in range(h):
        f = raw[i]
        line = bytearray(raw[i + 1: i + 1 + stride])
        i += 1 + stride
        for x in range(stride):
            a = line[x - bpp] if x >= bpp else 0
            b = prev[x]
            c = prev[x - bpp] if x >= bpp else 0
            if f == 1:
                line[x] = (line[x] + a) & 255
            elif f == 2:
                line[x] = (line[x] + b) & 255
            elif f == 3:
                line[x] = (line[x] + ((a + b) >> 1)) & 255
            elif f == 4:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                line[x] = (line[x] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        rows.append(line)
        prev = line
    bg = (14, 20, 34)
    out = bytearray()
    for line in rows:
        for x in range(w):
            if ctype == 3:
                per = 8 // depth
                idx = (line[x // per] >> (8 - depth * (x % per + 1))) & ((1 << depth) - 1)
                r, g, b = plte[idx * 3: idx * 3 + 3]
                al = trns[idx] if idx < len(trns) else 255
            elif ctype == 0:
                r = g = b = line[x]; al = 255
            elif ctype == 4:
                r = g = b = line[2 * x]; al = line[2 * x + 1]
            elif ctype == 2:
                r, g, b = line[3 * x: 3 * x + 3]; al = 255
            else:
                r, g, b, al = line[4 * x: 4 * x + 4]
            out += bytes((bg[0] + (r - bg[0]) * al // 255, bg[1] + (g - bg[1]) * al // 255,
                          bg[2] + (b - bg[2]) * al // 255))
    return w, h, bytes(out)


def resize_rgb(w, h, rgb, size):
    """Box-filter resize of RGB bytes to size x size."""
    out = bytearray()
    for y in range(size):
        y0, y1 = y * h // size, max(y * h // size + 1, (y + 1) * h // size)
        for x in range(size):
            x0, x1 = x * w // size, max(x * w // size + 1, (x + 1) * w // size)
            acc = [0, 0, 0]
            n = 0
            for yy in range(y0, y1):
                for xx in range(x0, x1):
                    p = (yy * w + xx) * 3
                    acc[0] += rgb[p]; acc[1] += rgb[p + 1]; acc[2] += rgb[p + 2]
                    n += 1
            out += bytes(v // n for v in acc)
    return bytes(out)


def badge_cache_path(badge_name):
    """Where a badge is kept on this computer, or None for an odd name."""
    name = str(badge_name)
    if not name.replace("_", "").isalnum() or not name.isascii():
        return None
    return os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(RECORDINGS_DIR))), "badges", name + ".rgb")


def badge_pixels(badge_name):
    """The badge as 48x48 RGB888: from this computer if it was fetched before (a set
    has up to a few hundred, and every game start needs them all), else downloaded."""
    if not badge_name:
        return None
    cache = badge_cache_path(badge_name)
    try:
        with open(cache or "", "rb") as f:
            rgb = f.read()
        if len(rgb) == BADGE_SIZE * BADGE_SIZE * 3:
            return rgb
    except OSError:
        pass
    rgb = download_badge(badge_name)
    if rgb is not None and cache:
        try:
            os.makedirs(os.path.dirname(cache), exist_ok=True)
            part = f"{cache}.{threading.get_ident()}.part"
            with open(part, "wb") as f:
                f.write(rgb)
            os.replace(part, cache)
        except OSError:
            pass
    return rgb


def download_badge(badge_name):
    """Downloads the badge and makes it 48x48 RGB888 (plain Python, any OS)."""
    try:
        req = urllib.request.Request(BADGE_URL.format(badge_name), headers={"User-Agent": "PSP-for-xeRAbora-bridge/1.0"})
        with urllib.request.urlopen(req, timeout=4) as r:
            png = r.read()
        w, h, rgb = decode_png(png)
        return resize_rgb(w, h, rgb, BADGE_SIZE)
    except Exception:
        return None


LOG_MODE = False     # --log: plain lines for a log file (no \\r status line)
NOTIFY = False       # --notify: macOS notifications for the important events
TEST_FILE = None     # --test-file: when this file appears, show a test notice on the PSP


def log(msg):
    if LOG_MODE:
        print(f"{time.strftime('%H:%M:%S')}  {msg}", flush=True)
    else:
        print(f"\r{time.strftime('%H:%M:%S')}  {msg}" + " " * 20, flush=True)


NOTIFY_HOOK = None   # set by the Windows app: called as NOTIFY_HOOK(title, text, sound)


def notify(title, text, sound=False):
    """A notification: the Windows app's hook, or macOS Notification Center (with --notify)."""
    if NOTIFY_HOOK:
        try:
            NOTIFY_HOOK(title, text, sound)
        except Exception:  # noqa: BLE001 - a notification must never stop the bridge
            pass
        return
    if not NOTIFY:
        return
    if sys.platform.startswith("linux"):
        try:  # desktop notification, if notify-send (libnotify) is installed
            subprocess.Popen(["notify-send", "-a", title, title, text],
                             stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        except OSError:
            pass
        return
    if sys.platform != "darwin":
        return
    def q(t):
        return t.replace("\\", "\\\\").replace('"', '\\"')
    script = f'display notification "{q(text)}" with title "{q(title)}"' + (' sound name "Glass"' if sound else "")
    try:
        subprocess.Popen(["osascript", "-e", script], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    except OSError:
        pass


def ding():
    if NOTIFY_HOOK or NOTIFY:
        return  # the notification plays the sound
    try:
        if sys.platform == "win32":
            import winsound
            winsound.MessageBeep(winsound.MB_ICONASTERISK)
        else:
            subprocess.Popen(["afplay", "/System/Library/Sounds/Glass.aiff"],
                             stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    except Exception:  # noqa: BLE001
        pass


# ---------------------------------------------------------------- USB side

class UsbLink:
    """Frames over the usbhostfs TCP channel: tag[4] + u32 length + payload."""

    def __init__(self, host, port):
        self.host, self.port = host, port
        self.sock = None
        self.frames = queue.Queue()
        self.alive = False
        self.lock = threading.Lock()  # several threads send: one frame at a time

    def connect(self):
        log(f"Connecting to usbhostfs_pc ({self.host}:{self.port})...")
        while True:
            try:
                self.sock = socket.create_connection((self.host, self.port), timeout=3)
                self.sock.settimeout(None)
                self.alive = True
                threading.Thread(target=self._reader, daemon=True).start()
                log("Connected. Waiting for the PSP: start a game with the plugin on.")
                return
            except OSError:
                time.sleep(1)

    def _reader(self):
        buf = b""
        while self.alive:
            try:
                chunk = self.sock.recv(65536)
            except OSError:
                break
            if not chunk:
                break
            buf += chunk
            while len(buf) >= 8:
                tag = buf[:4]
                (length,) = struct.unpack_from("<I", buf, 4)
                if not tag.isalpha() or length > 1 << 20:
                    buf = b""  # garbage, resync
                    break
                if len(buf) < 8 + length:
                    break
                self.frames.put((tag.decode(), buf[8:8 + length]))
                buf = buf[8 + length:]
        self.alive = False
        self.frames.put(("DOWN", b""))

    def send(self, tag, payload=b""):
        try:
            with self.lock:
                self.sock.sendall(tag.encode() + struct.pack("<I", len(payload)) + payload)
        except OSError:
            self.alive = False


# ---------------------------------------------------------------- client side

class Client:
    """UDP link to the xeRAbora client."""

    def __init__(self, host, port):
        self.addr = (host, port)
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.sock.bind(("127.0.0.1", 0))
        self.my_ip, self.my_port = self.sock.getsockname()
        self.packets = queue.Queue()
        threading.Thread(target=self._reader, daemon=True).start()

    def _reader(self):
        while True:
            try:
                data, _ = self.sock.recvfrom(65536)
            except OSError:
                continue
            self.packets.put(data)

    def send(self, data):
        if isinstance(data, str):
            data = data.encode()
        try:
            self.sock.sendto(data, self.addr)
        except OSError:
            pass

    def wait(self, prefix, timeout):
        """Next packet starting with prefix (others are handed to on_other)."""
        end = time.time() + timeout
        while time.time() < end:
            try:
                pkt = self.packets.get(timeout=max(0.01, end - time.time()))
            except queue.Empty:
                return None
            if pkt.startswith(prefix):
                return pkt
            self.on_other(pkt)
        return None

    def on_other(self, pkt):
        pass


def text_of(pkt):
    return pkt.split(b"\0", 1)[0].decode("utf-8", "replace").strip()


# ---------------------------------------------------------------- watch list

def parse_watch_file(data):
    magic, version, count, nbytes = struct.unpack_from("<4I", data, 0)
    if magic != RA_WATCH_MAGIC:
        raise ValueError("not a watch list")
    at = 16
    entries = list(struct.unpack_from(f"<{count}I", data, at))
    at += 4 * count
    nodes = []
    if len(data) >= at + 8:
        (m,) = struct.unpack_from("<I", data, at)
        if m == RA_NODE_MAGIC:
            (ncount,) = struct.unpack_from("<I", data, at + 4)
            at += 8
            for i in range(ncount):
                nodes.append(struct.unpack_from("<3I", data, at))
                at += 12
    list_hash = None
    if len(data) >= at + 36:
        (m,) = struct.unpack_from("<I", data, at)
        if m == RA_HASH_MAGIC:
            list_hash = data[at + 4:at + 36].decode("ascii", "replace")
    if sum(e >> 28 for e in entries) != nbytes:
        raise ValueError("entry sizes do not add up")
    return entries, nbytes, nodes, list_hash


# ---------------------------------------------------------------- offline recordings

REC_MAGIC = 0x31524152  # "RAR1"
RECORDINGS_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "host0", "recordings")
REPLAY_SPEED = 10  # offline recordings play back 10x faster than real time
REC_HEADER = 96


def read_recording(path):
    """Header, list blob and a generator of (vblank count, values) from a PSP .rec file.
    A file cut in the middle of a record (power off) just ends there."""
    data = open(path, "rb").read()
    if len(data) < REC_HEADER or struct.unpack_from("<I", data, 0)[0] != REC_MAGIC:
        raise ValueError("not a PSP RA recording")
    version, = struct.unpack_from("<I", data, 4)
    if version != 1:
        raise ValueError(f"recording version {version} is not supported")
    h = dict(
        hash=data[8:44].split(b"\0")[0].decode("ascii", "replace"),
        serial=data[44:60].split(b"\0")[0].decode("ascii", "replace"),
    )
    h["snap"], h["count"], h["bytes"], h["nodes"] = struct.unpack_from("<4I", data, 60)
    y, = struct.unpack_from("<H", data, 76)
    h["start"] = f"{y:04d}-{data[78]:02d}-{data[79]:02d} {data[80]:02d}:{data[81]:02d}:{data[82]:02d}"
    blob_len = h["count"] * 4 + h["nodes"] * 12
    blob = data[REC_HEADER:REC_HEADER + blob_len]
    snap = h["snap"]

    def frames():
        at = REC_HEADER + blob_len
        prev = None
        vcount = 0
        while at + 3 <= len(data):
            kind = data[at]
            vdelta, = struct.unpack_from("<H", data, at + 1)
            if kind == 1:
                if at + 3 + snap > len(data):
                    return
                prev = bytearray(data[at + 3:at + 3 + snap])
                at += 3 + snap
            elif kind == 2:
                if prev is None or at + 5 > len(data):
                    return
                n, = struct.unpack_from("<H", data, at + 3)
                if at + 5 + 3 * n > len(data):
                    return
                q = at + 5
                for _ in range(n):
                    off, = struct.unpack_from("<H", data, q)
                    if off < snap:
                        prev[off] = data[q + 2]
                    q += 3
                at = q
            else:
                return  # unknown record: stop safely
            vcount += vdelta
            yield vcount, bytes(prev)
    return h, blob, frames


# ---------------------------------------------------------------- bridge

# One replay at a time, whichever connection started it. When the PSP goes away and
# comes back during a replay, serve() makes a new Bridge: two replays at once would mix
# their frames in the client, and the jumps between them look like unlocks.
REPLAY_LOCK = threading.Lock()


class Bridge:
    def __init__(self, usb, client):
        self.usb = usb
        self.client = client
        self.client.on_other = self.on_client_packet
        self.game = None          # dict serial/hash/title from HELO
        self.game_started = time.time()
        self.last_unlock = 0
        self.loaded_hash = None   # hash whose watch list the PSP has
        self.count = 0
        self.snap_bytes = 0
        self.streaming = False
        self.prime_next = False   # the first live frame starts the client afresh (see prime_client)
        self.last_rai = 0
        self.stats = dict(snaps=0, bytes=0, gaps=0, gaps_s=0, last_seq=None, read_us=0, skipped=0, unlocks=0)
        self.wl_waiting = None    # pending WLAK/WLOK/WLER from the PSP
        self.refused = set()      # hashes RetroAchievements does not know (no endless retries)
        self.busy = False         # identifying / sending the list (a worker thread owns the client socket)
        self.diag = None          # pointer check: entries, nodes, value offsets
        self.diag_seen = {}       # node index -> first unreadable address it pointed to
        self.diag_last = 0

    # ---- packets from the client that are not part of a request/answer
    def on_client_packet(self, pkt):
        t = text_of(pkt)
        if t.startswith("RAU1"):
            parts = t.split()
            ach_id = int(parts[1]) if len(parts) > 1 and parts[1].isdigit() else 0
            points = int(parts[2]) if len(parts) > 2 and parts[2].isdigit() else 0
            self.stats["unlocks"] += 1
            self.last_unlock = ach_id
            ding()

            def announce():  # HTTP calls: keep them off the main loop
                info = achievement_info(ach_id)
                log(f"🏆 ACHIEVEMENT UNLOCKED! {info.get('title', '')} (id {ach_id}, {points} points)")
                notify(tr("unlocked_title"), f"{info.get('title', '')} (+{points})", sound=True)
                self.notify_psp(ach_id, points, info)
                discord_update(self)
            threading.Thread(target=announce, daemon=True).start()
        # RAO1/RAA1/RAC1 outside a request, RAR1 (reset), RAJ1 (gamepad): ignored

    # ---- identify + fetch the watch list from the client
    def identify(self):
        g = self.game
        self.client.send(f"RAP1 {self.client.my_ip} {self.client.my_port}")
        if self.client.wait(b"RAO1", 2) is None:
            log("❗ The xeRAbora client does not answer on 127.0.0.1:18194. Is it running? Waiting...")
            notify(APP, tr("client_silent"))
            while self.client.wait(b"RAO1", 2) is None:
                if not self.usb.alive:
                    return None
                self.client.send(f"RAP1 {self.client.my_ip} {self.client.my_port}")
        log("xeRAbora client is online.")

        log(f"Asking the client about {g['serial']} (hash {g['hash']})...")
        said_wait = False
        while self.usb.alive:
            self.client.send(f"RAQ1 {g['hash']} {g['serial']} {self.client.my_ip} {self.client.my_port}")
            pkt = self.client.wait(b"RAA1", 2)
            if pkt is None:
                continue
            t = text_of(pkt).split(" ", 2)
            if len(t) >= 2 and t[1] == "WAIT":
                if not said_wait:
                    log("The client is asking RetroAchievements...")
                    said_wait = True
                time.sleep(1)
                continue
            if len(t) >= 2 and t[1] == "NO":
                log(f"❌ RetroAchievements does not know this game: {t[2] if len(t) > 2 else ''}")
                notify(APP, tr("game_unknown", title=g['title']))
                self.refused.add(g["hash"])
                return None
            if len(t) >= 3 and t[1] == "OK":
                f = t[2].split(" ")
                total, chunks = int(f[0]), int(f[1])
                if len(f) >= 6:
                    g["ra_title"] = " ".join(f[5:])
                    log(f"✅ Game found: {g['ra_title']} — {f[2]} achievements, {f[3]} already unlocked.")
                else:
                    log("✅ Game found.")
                log(f"Watch list from the client: {total} bytes.")
                return self.fetch_list(total, chunks)
        return None

    def fetch_list(self, total, chunks):
        g = self.game
        data = bytearray(total)
        for idx in range(chunks):
            for attempt in range(10):
                self.client.send(f"RAG1 {g['hash']} {idx} {self.client.my_ip} {self.client.my_port}")
                pkt = self.client.wait(b"RAC1", 1)
                if pkt is None:
                    continue
                # "RAC1 <idx> <len> " + raw bytes
                sp1 = pkt.index(b" ", 5)
                sp2 = pkt.index(b" ", sp1 + 1)
                got_idx = int(pkt[5:sp1])
                length = int(pkt[sp1 + 1:sp2])
                if got_idx != idx:
                    continue
                data[idx * 896: idx * 896 + length] = pkt[sp2 + 1: sp2 + 1 + length]
                break
            else:
                log("❌ Could not get the watch list from the client.")
                return None
        return bytes(data)

    # ---- send the watch list to the PSP
    def diag_setup(self, entries, nodes):
        offs, off = [], 0
        for e in entries:
            offs.append(off)
            off += e >> 28
        self.diag = (entries, nodes, offs, off)
        self.diag_seen = {}
        self.diag_last = time.time()

    def diag_check(self, values):
        """Recomputes where every pointer chain points (same math as the plugin)
        and remembers chains that lead outside the memory the plugin reads."""
        if not self.diag:
            return
        entries, nodes, offs, direct = self.diag
        if len(values) < direct + len(nodes) * 8:
            return
        node_v = []
        ok = 0
        for i, (w, offset, scale) in enumerate(nodes):
            parent = w & 0xFFF
            size = (w >> 13) & 7
            shift = (w >> 16) & 31
            width = (w >> 21) & 63
            if (w >> 12) & 1:
                base = node_v[parent] if parent < i else 0
            else:
                psize = entries[parent] >> 28
                o = offs[parent]
                base = int.from_bytes(values[o:o + min(psize, 4)], "little")
            got_addr, got_v = struct.unpack_from("<2I", values, direct + i * 8)
            node_v.append(got_v)
            base >>= shift
            if 0 < width < 32:
                base &= (1 << width) - 1
            addr = (base * scale + offset) & 0xFFFFFFFF
            if got_addr:
                ok += 1
            if size in (1, 2, 4) and base != 0 and got_addr == 0 and i not in self.diag_seen:
                self.diag_seen[i] = addr
        self.diag_ok = (ok, len(nodes))
        now = time.time()
        if now - self.diag_last >= 10:
            self.diag_last = now
            new = {i: a for i, a in self.diag_seen.items() if a is not None}
            if new:
                def area(a):
                    if (self.game or {}).get("ps1"):
                        return "PS1 scratchpad (not read yet)" if 0x200000 <= a < 0x200400 else "outside PS1 memory"
                    if a & 0x08000000:
                        a = (a & 0x3FFFFFFF) - 0x08000000
                    if a < 0x00400000:
                        return "kernel memory"
                    if a < 0x00800000:
                        return "extra game memory 0x08400000-0x087FFFFF"
                    if a < 0x02000000:
                        return "main memory, but the read failed"
                    return "past the end of memory"
                parts = [f"#{i} -> RA 0x{a:08X} ({area(a)})" for i, a in sorted(new.items())[:6]]
                log(f"⚠️  Pointer chains lead where the plugin reads zeros: {len(new)} chain(s). "
                    + "; ".join(parts))
                for i in new:
                    self.diag_seen[i] = None  # reported; keep it out of later lines

    def send_list_to_psp(self, entries, nbytes, nodes):
        self.diag_setup(entries, nodes)
        blob = struct.pack(f"<{len(entries)}I", *entries)
        for n in nodes:
            blob += struct.pack("<3I", *n)
        self.wl_waiting = queue.Queue()
        self.usb.send("WLHD", struct.pack("<4I", len(entries), nbytes, len(nodes), len(blob)))
        if not self.wait_psp("WLAK", 0):
            return False
        for off in range(0, len(blob), WL_CHUNK):
            part = blob[off:off + WL_CHUNK]
            self.usb.send("WLCH", struct.pack("<I", off) + part)
            if not self.wait_psp("WLAK", off + len(part)):
                return False
        return self.wait_psp("WLOK", None)

    def wait_psp(self, tag, value, timeout=5):
        end = time.time() + timeout
        while time.time() < end:
            try:
                t, p = self.wl_waiting.get(timeout=0.2)
            except queue.Empty:
                continue
            if t == "WLER":
                log(f"❌ The PSP refused the watch list: {p.decode('ascii', 'replace')}")
                return False
            if t == tag and (value is None or struct.unpack_from("<I", p)[0] == value):
                if t == "WLOK":
                    c, b, n, s = struct.unpack_from("<4I", p)
                    self.count, self.snap_bytes = c, s
                    log(f"✅ The PSP took the watch list: {c} addresses, {n} pointer chains, {s} bytes per frame.")
                return True
        log(f"❌ The PSP did not answer ({tag}).")
        return False

    # ---- snapshots -> RA15
    def send_ra15(self, seq, read_us, skipped, values):
        g = self.game
        ident = (g["serial"][:15]).ljust(15, "~")
        np_ = max(1, (len(values) + RA_SNAP_CHUNK_BYTES - 1) // RA_SNAP_CHUNK_BYTES)
        if np_ > RA_SNAP_PARTS:
            return
        for pt in range(np_):
            part = values[pt * RA_SNAP_CHUNK_BYTES:(pt + 1) * RA_SNAP_CHUNK_BYTES]
            head = (f"RA15 sq={seq % 1000000:06d} us={min(read_us, 99999):05d} ds={min(skipped, 999999):06d}"
                    f" n={self.count:04d} vb={len(part):04d} pt={pt} np={np_} id={ident} ")
            self.client.send(head.encode("ascii") + part)

    def prime_client(self, seq, values):
        """Starts the client afresh on the first frame of a new stream (a recording or live play).

        The client's reset (RAP1) clears hit counts but not the previous value it keeps for
        every address. So the first frame of a new stream was compared with the last frame of
        the one before: in Gran Turismo the jump from a recording's last frame to the live menu
        unlocked 102 achievements that were never earned (#9). Here the client sees one frame of
        the new stream between two resets: the first reset makes every achievement wait (a
        waiting one cannot unlock), the frame sets each previous value to the new stream's, and
        the second reset drops whatever that frame counted. Then the stream starts as usual."""
        hello = f"RAP1 {self.client.my_ip} {self.client.my_port}"
        self.client.send(hello)
        time.sleep(0.05)
        self.send_ra15(seq, 0, 0, values)
        time.sleep(0.1)
        self.client.send(hello)
        time.sleep(0.05)

    def on_snap(self, p):
        seq, read_us, skipped, nbytes = struct.unpack_from("<4I", p)
        values = p[16:16 + nbytes]
        if self.prime_next:
            self.prime_next = False
            self.prime_client(seq, values)
            log("Fresh start for the client: values left from before do not count as changes.")
        st = self.stats
        if st["last_seq"] is not None and seq > st["last_seq"] + 1:
            st["gaps"] += seq - st["last_seq"] - 1
            st["gaps_s"] += seq - st["last_seq"] - 1
        st["last_seq"] = seq
        st["snaps"] += 1
        st["bytes"] += len(p)
        st["read_us"] = read_us
        st["skipped"] = skipped
        self.send_ra15(seq, read_us, skipped, values)
        try:
            self.diag_check(values)
        except Exception as e:  # a diagnostic must never stop the stream
            log(f"(pointer check: {e})")
            self.diag = None
        now = time.time()
        if now - self.last_rai >= 1:
            self.last_rai = now
            self.client.send(f"RAI1 {self.game['serial']} {self.game['hash']}")

    def sync_set(self, game):
        """Gets the set from the client and hands it to the PSP for offline cards."""
        data = fetch_set(self.client.addr, game["hash"])
        if data is None:
            log("Offline cards: the client does not offer the achievement set "
                "(xeRAbora 2.5.0 or newer is needed). Offline play still works; cards show after sync.")
            return
        try:
            achs = set_achievements(json.loads(data))
        except ValueError as e:
            log(f"Offline cards: the set from the client is unreadable ({e}).")
            return
        refresh_cache()
        unlocked = {aid for aid, a in ACH_CACHE.items() if a.get("state") == 2}
        blob = build_set_file(game["hash"], achs, unlocked)
        folder = os.path.join(os.path.dirname(RECORDINGS_DIR), "sets")
        os.makedirs(folder, exist_ok=True)
        path = os.path.join(folder, game["hash"] + ".set")
        with open(path + ".part", "wb") as f:
            f.write(blob)
        os.replace(path + ".part", path)
        left = sum(1 for a in achs if int(a["ID"]) not in unlocked)
        log(f"Offline cards: set ready, {len(achs)} achievements ({left} still to earn), {len(blob) // 1024} KB. Sending to the PSP...")
        if self.usb.alive and (self.game or {}).get("hash") == game["hash"]:
            self.usb.send("SETR", game["hash"].encode("ascii"))

    def notify_psp(self, ach_id, points, info):
        """Badge first (if it can be fetched), then the notice itself."""
        rgb = badge_pixels(info.get("badge"))
        if rgb is not None:
            self.usb.send("BDGH", struct.pack("<I", ach_id))
            for off in range(0, len(rgb), 1024):
                self.usb.send("BDGD", struct.pack("<I", off) + rgb[off:off + 1024])
                time.sleep(0.04)  # the PSP takes up to 4 KB at a time
        text = (info.get("title") or "").encode("utf-8")[:90] + b"\0" + (info.get("description") or "").encode("utf-8")[:100]
        self.usb.send("UNLK", struct.pack("<II", ach_id, points) + text)

    def test_notice(self):
        if not (self.usb.alive and self.streaming):
            log("The test notification works once a game is running with the plugin.")
            return

        def run():
            refresh_cache()
            achs = list(ACH_CACHE.values())
            info = dict(achs[0]) if achs else {}
            if info:
                info["title"] = "[TEST] " + (info.get("title") or "Notice test")
            else:
                info["title"] = "[TEST] no data from xeRAbora"
                info["description"] = LAST_STATE_ERROR[:90] or "client page not reachable"
                log(f"⚠️  Test: no data from the xeRAbora client: {LAST_STATE_ERROR}")
            if not info.get("description"):
                info["description"] = "If you can read this, notices work!"
            self.notify_psp(info.get("id", 0), info.get("points", 0), info)
            log("Sent a test notification to the PSP" + (" (with badge)." if info.get("badge") else "."))
        threading.Thread(target=run, daemon=True).start()

    # ---- main loop
    def run(self):
        global CURRENT
        CURRENT = self
        last_status = time.time()
        last_discord = time.time()
        while self.usb.alive:
            try:
                tag, p = self.usb.frames.get(timeout=0.2)
            except queue.Empty:
                tag = None
            # client packets that arrive while streaming (unlock notices);
            # while busy the worker thread reads them itself
            while not self.busy and not self.client.packets.empty():
                self.on_client_packet(self.client.packets.get())

            if tag == "DOWN":
                break
            if tag == "HELO" and p:
                lines = p.decode("utf-8", "replace").split("\n")
                if len(lines) >= 3:
                    game = dict(agent=lines[0], serial=lines[1], hash=lines[2],
                                title=lines[3] if len(lines) > 3 else "",
                                ps1=lines[0].endswith(" PS1"))
                    if self.busy:
                        continue  # identifying or replaying offline recordings: the PSP repeats HELO
                    if self.streaming and game["hash"] == (self.game or {}).get("hash"):
                        continue
                    if game["hash"] in self.refused:
                        continue
                    self.game = game
                    self.game_started = time.time()
                    self.streaming = False
                    log(f"[PSP] {game['agent']}: {game['title']} ({game['serial']}), hash {game['hash']}")
                    notify(APP, tr("psp_connected", title=game['title']))
                    self.start_game()
            elif tag == "SNAP":
                if self.streaming:
                    self.on_snap(p)
                elif not self.busy:
                    self.usb.send("STOP")  # PSP streams a list we did not give it: start over
            elif tag in ("WLAK", "WLOK", "WLER") and self.wl_waiting is not None:
                self.wl_waiting.put((tag, p))
            elif tag == "SETK":
                answer = p.decode("ascii", "replace")
                log(f"⚠️  Offline cards: the PSP could not save the set ({answer})." if answer.startswith("failed")
                    else f"✅ Offline cards: the PSP saved the set ({answer}).")
            elif tag == "NOTE":
                log(f"[PSP] {p.decode('ascii', 'replace')}")

            if self.streaming and time.time() - last_discord >= 30:
                threading.Thread(target=discord_update, args=(self,), daemon=True).start()
                last_discord = time.time()
            if TEST_FILE and os.path.exists(TEST_FILE):
                try:
                    os.remove(TEST_FILE)
                except OSError:
                    pass
                self.test_notice()
            if time.time() - last_status >= (30 if LOG_MODE else 1) and self.streaming:
                st = self.stats
                total = st["snaps"] + st["gaps_s"]
                miss = 100 * st["gaps_s"] // total if total else 0
                line = (f"{st['snaps']:3d} fps | skipped: {miss:2d}% | {st['bytes'] / 1024:5.1f} KB/s | "
                        f"memory read: {st['read_us']} us | unlocked: {st['unlocks']}")
                if LOG_MODE:
                    st["snaps"] = st["snaps"] // 30
                    line = f"{time.strftime('%H:%M:%S')}  {st['snaps']:3d} fps (average) | skipped: {miss:2d}% | unlocked: {st['unlocks']}"
                    ok = getattr(self, "diag_ok", None)
                    if ok and ok[1]:
                        line += f" | pointer chains read: {ok[0]}/{ok[1]}"
                    print(line, flush=True)
                    threading.Thread(target=self.log_ach_states, daemon=True).start()
                else:
                    print(f"\r  {line} | t+Enter = test notification   ", end="", flush=True)
                st["snaps"] = st["bytes"] = st["gaps_s"] = 0
                last_status = time.time()
        discord_clear()
        log("PSP disconnected.")

    def log_ach_states(self):
        """One line on what the client thinks of the set: active / disabled / progress."""
        try:
            achs = client_achievements()
            if not achs:
                return
            names = {0: "waiting", 1: "active", 2: "unlocked", 3: "disabled"}
            counts = {}
            for a in achs:
                counts[a.get("state")] = counts.get(a.get("state"), 0) + 1
            parts = [f"{names.get(k, k)}: {v}" for k, v in sorted(counts.items(), key=lambda x: str(x[0]))]
            prog = [f"{a.get('title')} ({a.get('measured')})" for a in achs if a.get("measured")][:4]
            log("   Client's view of the set: " + ", ".join(parts) + (" | progress: " + "; ".join(prog) if prog else ""))
        except Exception as e:  # noqa: BLE001
            log(f"   (achievement states unavailable: {e})")

    # ---- offline recordings: replay them into the client before the live game
    def replay_pending(self):
        with REPLAY_LOCK:
            self._replay_pending()

    def _drop_synced(self, folder, name):
        """True (and the file is gone) when this very recording was synced before: "Install on
        PSP" copies recordings to the computer, and the PSP sends the same ones later."""
        path = os.path.join(folder, name)
        try:
            with open(path, "rb") as a, open(os.path.join(folder, "done", name), "rb") as b:
                if a.read() != b.read():
                    return False
            os.remove(path)
        except OSError:
            return False
        log(f"{name}: already synced, skipped.")
        return True

    def _replay_pending(self):
        folder = RECORDINGS_DIR
        if not folder or not os.path.isdir(folder):
            return
        files = sorted(f for f in os.listdir(folder) if f.endswith(".rec") and not self._drop_synced(folder, f))
        if not files:
            return
        live_game = self.game
        log(f"📼 Offline recordings from the PSP: {len(files)}. Syncing them before the game starts...")
        notify(APP, tr("sync_start", n=len(files)))
        try:
            for name in files:
                if not self.usb.alive:
                    return          # the PSP is gone: the rest waits for the next connection
                self.replay_one(os.path.join(folder, name))
        finally:
            self.game = live_game

    def _move(self, path, sub):
        d = os.path.join(os.path.dirname(path), sub)
        os.makedirs(d, exist_ok=True)
        try:
            os.replace(path, os.path.join(d, os.path.basename(path)))
        except OSError:
            pass

    def replay_one(self, path):
        name = os.path.basename(path)
        try:
            h, blob, frames = read_recording(path)
        except (OSError, ValueError, struct.error) as e:
            log(f"❌ {name}: unreadable ({e}). Moving it to recordings/failed.")
            self._move(path, "failed")
            return
        self.game = dict(agent="recording", serial=h["serial"], hash=h["hash"], title=h["serial"])
        log(f"📼 {name}: game {h['serial']}, started {h['start']}.")
        data = self.identify()
        if data is None:
            log(f"❌ {name}: the client could not load the game. Keeping the recording for the next time.")
            return
        title = self.game.get("ra_title") or h["serial"]
        notify(APP, tr("sync_game", title=title))
        try:
            entries, nbytes, nodes, _ = parse_watch_file(data)
        except (ValueError, struct.error) as e:
            log(f"❌ {name}: the client's watch list is damaged ({e}).")
            return
        now_blob = struct.pack(f"<{len(entries)}I", *entries) + b"".join(struct.pack("<3I", *n) for n in nodes)
        if now_blob != blob:
            log(f"❌ {name}: the achievement set changed after the recording (other addresses). "
                f"It cannot be replayed; moving it to recordings/mismatch.")
            self._move(path, "mismatch")
            return
        self.count = h["count"]
        refresh_cache()
        unlocks_before = self.stats["unlocks"]
        total = sum(1 for _ in frames())
        log(f"▶️  Replaying {total} frames (~{total / 60 / 60:.1f} min of play) at x{REPLAY_SPEED}...")
        for vc, vals in frames():  # a fresh start: the last stream's values must not count (#9)
            self.prime_client(vc, vals)
            break
        sent, t0, last_rai = 0, time.time(), 0
        per_batch = 20
        for vc, vals in frames():
            self.send_ra15(vc, 0, 0, vals)
            sent += 1
            if sent % per_batch == 0:
                if not self.usb.alive:
                    log(f"⏸️  {name}: the PSP disconnected during the sync. It starts over at the next connection.")
                    return
                # pace to 60 * REPLAY_SPEED frames per second; let unlock notices through
                target = t0 + sent / (60.0 * REPLAY_SPEED)
                delay = target - time.time()
                if delay > 0:
                    time.sleep(delay)
                while not self.client.packets.empty():
                    self.on_client_packet(self.client.packets.get())
                if time.time() - last_rai >= 1:
                    last_rai = time.time()
                    self.client.send(f"RAI1 {h['serial']} {h['hash']}")
            if sent % max(1, total // 10) == 0:
                log(f"   ... {100 * sent // max(1, total)}%")
        time.sleep(2)  # the client submits the last unlocks
        while not self.client.packets.empty():
            self.on_client_packet(self.client.packets.get())
        got = self.stats["unlocks"] - unlocks_before
        log(f"✅ {name}: done in {time.time() - t0:.0f} s. Achievements from offline play: {got}.")
        notify(APP, tr("sync_done", n=got, title=title), sound=got > 0)
        self._move(path, "done")

    def start_game(self):
        # identification and list transfer run in a thread so USB frames keep flowing
        def work():
            try:
                job()
            finally:
                self.busy = False

        def job():
            self.replay_pending()
            data = self.identify()
            if data is None:
                return
            try:
                entries, nbytes, nodes, list_hash = parse_watch_file(data)
            except (ValueError, struct.error) as e:
                log(f"❌ The watch list is damaged: {e}")
                return
            ps1 = bool((self.game or {}).get("ps1"))
            if ps1:
                # PS1: RA 0x000000-0x1FFFFF is PS1 RAM; 0x200000-0x2003FF the scratchpad (not read yet)
                outside = [e for e in entries if (e & 0x0FFFFFFF) >= 0x00200000]
                zero = []
            else:
                outside = [e for e in entries if not (0x00800000 <= (e & 0x0FFFFFFF) < 0x02000000)]
                zero = [e for e in outside if (e & 0x0FFFFFFF) == 0]
                outside = [e for e in outside if (e & 0x0FFFFFFF) != 0]
            if ps1 and outside:
                log(f"⚠️  {len(outside)} of {len(entries)} addresses are in the PS1 scratchpad "
                    f"(for example RA 0x{outside[0] & 0x0FFFFFFF:08X}), which the plugin does not read yet: "
                    f"achievements that use them may not unlock.")
            elif ps1:
                log("PS1 game: every address is in PS1 memory, the whole set should work.")
            elif zero:
                log("Address 0 in the set: usually a placeholder in conditions (kernel memory on the PSP); it reads as 0.")
            if outside and not ps1:
                log(f"⚠️  {len(outside)} of {len(entries)} addresses lie outside the PSP's main memory "
                    f"(for example RA 0x{outside[0] & 0x0FFFFFFF:08X}). The plugin reads zeros there: "
                    f"achievements that use them may not unlock.")
                notify(APP, tr("outside_ram", n=len(outside)))
            elif not zero and not ps1:
                log("Every address is in the PSP's main memory: the whole set should work.")
            log(f"Sending the watch list to the PSP: {len(entries)} addresses, {len(nodes)} pointer chains...")
            if self.send_list_to_psp(entries, nbytes, nodes):
                self.loaded_hash = self.game["hash"]
                self.prime_next = True
                self.streaming = True
                log("▶️  Game memory is flowing to xeRAbora. Play! Unlocks show up here.")
                n = refresh_cache()
                if n:
                    log(f"Titles and badges: {n} achievements from the xeRAbora client.")
                else:
                    log(f"⚠️  Could not get the achievement titles from the client: {LAST_STATE_ERROR}")
                notify(APP, tr("game_ready", title=self.game['title']))
                threading.Thread(target=self.sync_set, args=(dict(self.game),), daemon=True).start()
                threading.Thread(target=discord_update, args=(self,), daemon=True).start()
        self.busy = True
        threading.Thread(target=work, daemon=True).start()

# ---- the achievement set for offline cards (xeRAbora client 2.5.0+, RAD1/RAE1)

SET_CHUNK = 896
WARNING_ID = 101000000      # ids above this are notices the server adds, not achievements


def fetch_set(client_addr, game_hash, tries=4):
    """The set as the client got it from RetroAchievements (JSON bytes), or None
    when the client does not offer it (older than 2.5.0, or still loading)."""
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.bind(("127.0.0.1", 0))
    sock.settimeout(1.0)
    port = sock.getsockname()[1]

    def chunk(i):
        for _ in range(tries):
            sock.sendto(f"RAD1 {game_hash} {i} 127.0.0.1 {port}".encode(), client_addr)
            end = time.time() + 1.0
            while time.time() < end:
                try:
                    d, _ = sock.recvfrom(4096)
                except socket.timeout:
                    break
                p = d.split(b" ", 4)
                if len(p) == 5 and p[0] == b"RAE1" and int(p[1]) == i:
                    return int(p[3]), p[4][:int(p[2])]
        return None

    try:
        first = chunk(0)
        if first is None:
            return None
        total, data = first
        for i in range(1, (total + SET_CHUNK - 1) // SET_CHUNK):
            c = chunk(i)
            if c is None:
                return None
            data += c[1]
        return data[:total] if len(data) >= total else None
    finally:
        sock.close()


def set_achievements(game):
    """Achievement records from the server's JSON (new "Sets" form or old "PatchData")."""
    out = []
    sets = game.get("Sets")
    if sets is None and isinstance(game.get("PatchData"), dict):
        sets = [game["PatchData"]]
    for st in sets or []:
        for a in st.get("Achievements") or []:
            try:
                aid = int(a.get("ID", 0))
            except (TypeError, ValueError):
                continue
            if aid <= 0 or aid > WARNING_ID:
                continue
            if a.get("Flags") not in (None, 3):       # 3 = core; unofficial ones stay off
                continue
            if not a.get("MemAddr"):
                continue
            out.append(a)
    return out


def build_set_file(game_hash, achs, unlocked, badge_fn=badge_pixels):
    """The .set file the PSP reads (format: src/offline_ach.h)."""
    records, badges = b"", []
    # badges for all: the unlocked ones are shown in the XMB. What the game still needs comes first.
    order = sorted(achs, key=lambda a: int(a["ID"]) in unlocked)
    number = {}
    for a in order:
        rgb = badge_fn(a.get("BadgeName"))
        if rgb is not None and len(rgb) == BADGE_SIZE * BADGE_SIZE * 3:
            badges.append(rgb)
            number[int(a["ID"])] = len(badges)
    for a in achs:
        aid = int(a["ID"])
        done = aid in unlocked
        badge = number.get(aid, 0)
        t = (a.get("Title") or "").encode("utf-8")[:200] + b"\0"
        d = (a.get("Description") or "").encode("utf-8")[:300] + b"\0"
        m = a["MemAddr"].encode("ascii", "replace") + b"\0"
        if len(m) > 65535:
            continue
        records += struct.pack("<IHBBHHHH", aid, int(a.get("Points") or 0) & 0xFFFF,
                               1 if done else 0, 0, badge, len(t), len(d), len(m)) + t + d + m
    n = sum(1 for _ in _iter_records(records))
    head = b"RAS1" + struct.pack("<III", n, len(records), 52 + len(records))
    head += game_hash.encode("ascii")[:32].ljust(32, b"0") + struct.pack("<I", int(time.time()))
    return head + records + b"".join(badges)


def _iter_records(records):
    pos = 0
    while pos + 16 <= len(records):
        tl, dl, ml = struct.unpack_from("<HHH", records, pos + 10)
        yield pos
        pos += 16 + tl + dl + ml



CURRENT = None


def keyboard():
    for line in sys.stdin:
        if line.strip().lower() == "t" and CURRENT is not None:
            CURRENT.test_notice()


# ---------------------------------------------------------------- Discord status
# "Playing PSP for xeRAbora: <game>, 🏆 3 / 136" under the user's name in Discord,
# through the Discord app's local IPC (Rich Presence). Only while a game streams
# over the cable. Off: --no-discord, or a file no_discord.txt next to the app.
DISCORD_APP_ID = "1582124077131370508"
DISCORD_ON = True


def discord_disabled():
    if not DISCORD_ON or os.environ.get("PSPXB_NO_DISCORD"):
        return True
    for d in (os.path.dirname(os.path.abspath(__file__)), os.path.dirname(os.path.abspath(sys.executable)), os.getcwd()):
        if os.path.exists(os.path.join(d, "no_discord.txt")):
            return True
    return False


_SAID_GAME_KEYS = False


def client_game():
    """Game id, icon URL and Rich Presence text from the xeRAbora client's page, if it has them."""
    out = {}
    try:
        with _NO_PROXY.open(CLIENT_PAGE, timeout=5) as r:
            raw = r.read().decode("utf-8", "replace")
        import re
        fixed = re.sub(r'(":-?\d+),(\d+)(?=[,}\]])', r"\1.\2", raw)
        fixed = re.sub(r':\s*-?(nan|inf|NaN|Infinity)\b', ":null", fixed)
        state = json.loads(fixed)
    except Exception:  # noqa: BLE001
        return out

    def walk(node):
        if isinstance(node, dict):
            if "achievements" in node and any(k in node for k in ("title", "name")):
                for k, v in node.items():
                    kl = k.lower()
                    if kl in ("id", "game_id", "gameid") and isinstance(v, int) and v > 0:
                        out.setdefault("id", v)
                    elif isinstance(v, str) and v and ("icon" in kl or kl in ("image", "image_url", "badge_url")):
                        out.setdefault("icon", v)
                    elif isinstance(v, str) and v and "presence" in kl:
                        out.setdefault("presence", v)
            for k, v in node.items():
                if isinstance(v, str) and v and "presence" in k.lower():
                    out.setdefault("presence", v)
                walk(v)
        elif isinstance(node, list):
            for v in node:
                walk(v)
    walk(state)
    global _SAID_GAME_KEYS
    if not out.get("icon") and not _SAID_GAME_KEYS:
        _SAID_GAME_KEYS = True
        keys = sorted({k for k in (state.get("game") or {}) if isinstance(state.get("game"), dict)} if isinstance(state, dict) else [])
        log("Discord: the client gives no game picture, showing an achievement badge instead"
            + (f" (game fields: {', '.join(keys)[:200]})" if keys else "") + ".")
    icon = out.get("icon", "")
    if icon.startswith("/"):
        out["icon"] = "https://media.retroachievements.org" + icon
    elif icon and not icon.startswith("http"):
        out["icon"] = "https://media.retroachievements.org/Images/" + icon + ("" if icon.endswith(".png") else ".png")
    return out


class DiscordPresence:
    """Talks to the Discord app on this computer. Never raises and never blocks
    the bridge: without Discord it quietly tries again later."""

    def __init__(self):
        self.conn = None
        self.want = None          # the activity to show (None: clear)
        self.shown = "-"          # what Discord shows now (json), "-" = unknown
        self.next_try = 0.0
        self.said_ok = False
        self.wake = threading.Event()
        threading.Thread(target=self._loop, daemon=True).start()

    # -- the IPC: frames of <u32 op><u32 length><json>
    def _paths(self):
        if os.name == "nt":
            return [r"\\.\pipe\discord-ipc-%d" % i for i in range(10)]
        out = []
        for base in [os.environ.get(k) for k in ("XDG_RUNTIME_DIR", "TMPDIR", "TMP", "TEMP")] + ["/tmp"]:
            if not base:
                continue
            for sub in ("", "app/com.discordapp.Discord", "snap.discord", ".flatpak/com.discordapp.Discord/xdg-run"):
                for i in range(10):
                    out.append(os.path.join(base, sub, f"discord-ipc-{i}"))
        return out

    def _write(self, op, obj):
        data = json.dumps(obj).encode("utf-8")
        frame = struct.pack("<II", op, len(data)) + data
        if os.name == "nt":
            self.conn.write(frame)
            self.conn.flush()
        else:
            self.conn.sendall(frame)

    def _read_exact(self, n):
        buf = b""
        while len(buf) < n:
            part = self.conn.read(n - len(buf)) if os.name == "nt" else self.conn.recv(n - len(buf))
            if not part:
                raise OSError("Discord closed the connection")
            buf += part
        return buf

    def _read(self):
        op, n = struct.unpack("<II", self._read_exact(8))
        return op, json.loads(self._read_exact(n).decode("utf-8", "replace") or "{}")

    def _close(self):
        try:
            if self.conn:
                self.conn.close()
        except OSError:
            pass
        self.conn = None
        self.shown = "-"

    def _connect(self):
        for path in self._paths():
            try:
                if os.name == "nt":
                    self.conn = open(path, "r+b", buffering=0)
                else:
                    if not os.path.exists(path):
                        continue
                    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
                    s.settimeout(5)
                    s.connect(path)
                    self.conn = s
                self._write(0, {"v": 1, "client_id": DISCORD_APP_ID})
                op, data = self._read()
                if op == 1 and data.get("evt") == "READY":
                    if not self.said_ok:
                        log("Discord: connected, your status shows the game while it streams.")
                        self.said_ok = True
                    return True
                self._close()
            except (OSError, ValueError, struct.error, AttributeError):
                self._close()
        return False

    def _loop(self):
        while True:
            self.wake.wait(5)
            self.wake.clear()
            want = json.dumps(self.want, sort_keys=True)
            if want == self.shown:
                continue
            if self.conn is None:
                if time.time() < self.next_try or (self.want is None and self.shown == "-"):
                    continue
                if not self._connect():
                    self.next_try = time.time() + 20
                    continue
            try:
                self._write(1, {"cmd": "SET_ACTIVITY", "nonce": str(time.time()),
                                "args": {"pid": os.getpid(), "activity": self.want}})
                op, data = self._read()
                if data.get("evt") == "ERROR":
                    log(f"Discord did not take the status: {data.get('data', {}).get('message', data)}")
                self.shown = want
            except (OSError, ValueError, struct.error):
                self._close()
                self.next_try = time.time() + 5

    # -- what the bridge calls
    def show(self, title, unlocked, total, started, extra=None):
        extra = extra or {}
        act = {"type": 0, "details": (title or "PSP")[:128], "timestamps": {"start": int(started)}}
        count = f"🏆 {unlocked} / {total}" if total else ""
        act["state"] = (extra.get("presence") or count or "RetroAchievements")[:128]
        hover = " · ".join(x for x in (extra.get("icon_text"), count) if x) or "RetroAchievements"
        assets = {"large_image": extra.get("icon") or "logo", "large_text": hover[:128]}
        act["assets"] = assets
        if extra.get("id"):
            act["buttons"] = [{"label": "RetroAchievements", "url": f"https://retroachievements.org/game/{extra['id']}"}]
        self.want = act
        self.wake.set()

    def clear(self):
        self.want = None
        self.wake.set()


DISCORD = None


def discord_update(bridge):
    """Refresh the status from the client's view of the set (call off the main loop)."""
    global DISCORD
    if discord_disabled() or not bridge.streaming or not bridge.game:
        return
    if DISCORD is None:
        DISCORD = DiscordPresence()
    achs = client_achievements()
    total = len([a for a in achs if isinstance(a.get("id"), int) and a.get("id") < WARNING_ID])
    unlocked = len([a for a in achs if a.get("state") == 2 and isinstance(a.get("id"), int) and a.get("id") < WARNING_ID])
    g = bridge.game
    extra = client_game()
    if not extra.get("icon"):
        # no game picture from the client: the badge of the last unlocked achievement
        # (this session first), else of any unlocked one, else of the first in the set
        real = [a for a in achs if isinstance(a.get("id"), int) and a.get("id") < WARNING_ID and a.get("badge")]
        pick = next((a for a in real if a.get("id") == getattr(bridge, "last_unlock", 0)), None)
        pick = pick or next((a for a in reversed(real) if a.get("state") == 2), None) or (real[0] if real else None)
        if pick:
            extra["icon"] = BADGE_URL.format(pick.get("badge"))
            extra["icon_text"] = pick.get("title") or ""
    DISCORD.show(g.get("ra_title") or g.get("title"), unlocked, total, bridge.game_started, extra)


def discord_clear():
    if DISCORD is not None:
        DISCORD.clear()


def serve(client="127.0.0.1:18194", usb=f"{USB_HOST}:{USB_PORT}", stop=None):
    """Runs the bridge until stop (a threading.Event) is set: reconnects
    to usbhostfs_pc and to the client whenever either goes away."""
    ch, cp = client.split(":")
    uh, up = usb.split(":")
    while stop is None or not stop.is_set():
        link = UsbLink(uh, int(up))
        link.connect()
        Bridge(link, Client(ch, int(cp))).run()
        time.sleep(1)


def main():
    if sys.stdin is not None:
        threading.Thread(target=keyboard, daemon=True).start()
    ap = argparse.ArgumentParser(description="PSP for xeRAbora: bridge between the PSP and the xeRAbora client")
    ap.add_argument("--client", default="127.0.0.1:18194", help="xeRAbora client address")
    ap.add_argument("--usb", default=f"{USB_HOST}:{USB_PORT}", help="usbhostfs_pc channel 4")
    ap.add_argument("--log", action="store_true", help="plain log lines (for a log file)")
    ap.add_argument("--notify", action="store_true", help="desktop notifications (macOS; Linux with notify-send)")
    ap.add_argument("--test-file", help="show a test notice on the PSP when this file appears")
    ap.add_argument("--recordings", help="folder the PSP copies offline recordings to (host0:/recordings)")
    ap.add_argument("--replay-speed", type=int, default=10, help="offline replay speed (x real time)")
    ap.add_argument("--lang", default="", help="language of the notifications: en, pt, es, ru (default: the computer's)")
    ap.add_argument("--no-discord", action="store_true", help="do not show the game in your Discord status")
    a = ap.parse_args()
    global DISCORD_ON
    DISCORD_ON = not a.no_discord
    set_lang(a.lang)
    global LOG_MODE, NOTIFY, TEST_FILE, RECORDINGS_DIR, REPLAY_SPEED
    LOG_MODE, NOTIFY, TEST_FILE = a.log, a.notify, a.test_file
    if a.recordings:
        RECORDINGS_DIR = a.recordings
    REPLAY_SPEED = max(1, a.replay_speed)
    try:
        serve(a.client, a.usb)
    except KeyboardInterrupt:
        print("\nBye!")


if __name__ == "__main__":
    main()
