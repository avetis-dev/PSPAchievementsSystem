"""PC tests of the bridge and the installer: python3 test/test_bridge.py"""
import os
import queue
import shutil
import struct
import sys
import tempfile
import threading
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "mac"))
import psp_install          # noqa: E402
import ra_bridge as rb      # noqa: E402

rb.log = lambda m: None
rb.notify = lambda *a, **k: None
rb.ding = lambda: None
rb.refresh_cache = lambda: 0
rb.DISCORD_ON = False

ENTRY = (4 << 28) | 0x00900000
WATCH = struct.pack("<4I", rb.RA_WATCH_MAGIC, 1, 1, 4) + struct.pack("<I", ENTRY)


def recording(frames):
    h = bytearray(rb.REC_HEADER)
    struct.pack_into("<2I", h, 0, rb.REC_MAGIC, 1)
    h[8:40] = b"a" * 32
    h[44:53] = b"UCES01245"
    struct.pack_into("<4I", h, 60, 4, 1, 4, 0)
    struct.pack_into("<H", h, 76, 2026)
    return bytes(h) + struct.pack("<I", ENTRY) + b"".join(
        b"\x01" + struct.pack("<H", 1) + struct.pack("<I", i) for i in range(frames))


class FakeClient:
    my_ip, my_port = "127.0.0.1", 1

    def __init__(self, who, seen):
        self.who, self.seen, self.packets = who, seen, queue.Queue()

    def send(self, p):
        if isinstance(p, bytes) and p.startswith(b"RA15"):
            self.seen.append((time.time(), self.who))


class FakeUsb:
    alive = True

    def send(self, *a):
        pass


def make_bridge(who, seen):
    usb = FakeUsb()
    b = rb.Bridge(usb, FakeClient(who, seen))
    b.identify = lambda: WATCH if usb.alive else None
    b.send_list_to_psp = lambda *a: False
    b.game = dict(agent="x", serial="UCES01245", hash="a" * 32, title="GT")
    return usb, b


def test_reconnect_during_replay():
    """The PSP drops off during a sync and comes back: one replay at a time, whole, once."""
    d = tempfile.mkdtemp()
    try:
        rb.RECORDINGS_DIR = os.path.join(d, "host0", "recordings")
        os.makedirs(rb.RECORDINGS_DIR)
        with open(os.path.join(rb.RECORDINGS_DIR, "x.rec"), "wb") as f:
            f.write(recording(1500))
        seen = []
        usb1, b1 = make_bridge("first", seen)
        b1.start_game()
        time.sleep(1.0)
        usb1.alive = False
        usb2, b2 = make_bridge("second", seen)
        b2.start_game()
        end = time.time() + 20
        while b2.busy and time.time() < end:
            time.sleep(0.05)
        first2 = next(i for i, (_, w) in enumerate(seen) if w == "second")
        assert all(w == "second" for _, w in seen[first2:]), "two replays mixed their frames"
        assert len(seen) - first2 == 1501, len(seen) - first2        # the priming frame + all of them
        assert os.listdir(os.path.join(rb.RECORDINGS_DIR, "done")) == ["x.rec"]
    finally:
        shutil.rmtree(d)


def test_badge_cache():
    d = tempfile.mkdtemp()
    try:
        rb.RECORDINGS_DIR = os.path.join(d, "host0", "recordings")
        calls = []
        real = rb.download_badge
        rb.download_badge = lambda n: calls.append(n) or (b"\x07" * (48 * 48 * 3) if n != "none" else None)
        try:
            assert rb.badge_pixels("123") == rb.badge_pixels("123") and calls == ["123"]
            assert rb.badge_pixels("none") is None and rb.badge_pixels("none") is None
            assert calls == ["123", "none", "none"]                  # a failed download is tried again
            rb.badge_pixels("../../x")
            assert rb.badge_cache_path("../../x") is None and os.listdir(d) == ["badges"]
        finally:
            rb.download_badge = real
    finally:
        shutil.rmtree(d)


def test_installer_keeps_other_lines():
    d = tempfile.mkdtemp()
    try:
        files = []
        for n in psp_install.FILES:
            files.append(os.path.join(d, n))
            with open(files[-1], "wb") as f:
                f.write(b"prx")
        stick = os.path.join(d, "stick")
        os.makedirs(os.path.join(stick, "SEPLUGINS"))
        txt = os.path.join(stick, "SEPLUGINS", "PLUGINS.TXT")
        other = "vsh, ms0:/SEPLUGINS/caf\xe9\x85.prx, on".encode("latin-1")      # not UTF-8
        with open(txt, "wb") as f:
            f.write(other + b"\r\ngame, ms0:/x/PSPAchievementsNG.prx, on\r\n")
        for _ in range(2):                                                    # twice: nothing doubles
            ok, report = psp_install.install(stick, files)
            assert ok, report
        with open(txt, "rb") as f:
            lines = f.read().split(b"\r\n")
        assert lines[0] == other, lines
        assert len(lines) == 4 and b"NG" not in b"".join(lines), lines
        assert not os.path.exists(txt + ".new")
    finally:
        shutil.rmtree(d)


def test_installer_xmb():
    """The XMB part: on, kept by a plain update, off again; other vsh lines stay."""
    d = tempfile.mkdtemp()
    try:
        src = os.path.join(d, "zip")
        os.makedirs(src)
        for n in psp_install.FILES + (psp_install.XMB_FILE,):
            with open(os.path.join(src, n), "wb") as f:
                f.write(n.encode())
        stick = os.path.join(d, "stick")
        sep = os.path.join(stick, "SEPLUGINS")
        os.makedirs(sep)
        txt, prx = os.path.join(sep, "PLUGINS.TXT"), os.path.join(sep, "pspforxerabora", "xmb.prx")
        with open(txt, "w", newline="") as f:
            f.write("vsh, ms0:/SEPLUGINS/other.prx, on")            # no line end
        line = "vsh, ms0:/SEPLUGINS/pspforxerabora/xmb.prx, on"

        def lines():
            with open(txt, newline="") as f:
                return f.read().replace("\r\n", "\n").split("\n")

        assert psp_install.install(stick, src)[0] and line not in lines() and not os.path.exists(prx)
        for _ in range(2):
            assert psp_install.install(stick, src, xmb=True)[0]
            assert lines().count(line) == 1 and os.path.isfile(prx), lines()
        open(os.path.join(os.path.dirname(prx), "xmb.boot"), "w").close()
        with open(prx, "w") as f:
            f.write("older")
        assert psp_install.install(stick, src)[0] and lines().count(line) == 1
        with open(prx) as f:
            assert f.read() == "xmb.prx"
        assert psp_install.install(stick, src, xmb=True)[0] and not os.path.exists(os.path.join(os.path.dirname(prx), "xmb.boot"))
        with open(txt, "a", newline="") as f:
            f.write("vsh, ms0:/seplugins/PSPforxerabora/XMB.prx, off\n")
        assert psp_install.install(stick, src, xmb=True)[0] and sum("xmb.prx" in x.lower() for x in lines()) == 1
        assert psp_install.install(stick, src, xmb=False)[0]
        assert not any("xmb.prx" in x.lower() for x in lines()) and lines()[0] == "vsh, ms0:/SEPLUGINS/other.prx, on", lines()
        os.remove(os.path.join(src, "xmb.prx"))                       # a copy of the app without it
        assert psp_install.install(stick, src, xmb=True)[0] and not any("xmb.prx" in x for x in lines())
    finally:
        shutil.rmtree(d)


def test_install_saves_recordings():
    """Unsynced play is copied to the computer, stays on the PSP, and syncs only once."""
    d = tempfile.mkdtemp()
    try:
        files = []
        for n in psp_install.FILES:
            files.append(os.path.join(d, n))
            open(files[-1], "wb").close()
        rec = os.path.join(d, "stick", "SEPLUGINS", "pspforxerabora", "rec")
        os.makedirs(rec)
        for n in ("x.rec", "old.sent"):
            with open(os.path.join(rec, n), "wb") as f:
                f.write(recording(60))
        pc = rb.RECORDINGS_DIR = os.path.join(d, "host0", "recordings")
        ok, report = psp_install.install(os.path.join(d, "stick"), files, pc)
        assert ok and any("1 recording" in r for r in report), report
        assert os.listdir(pc) == ["x.rec"] and sorted(os.listdir(rec)) == ["old.sent", "x.rec"]
        seen = []
        _, b = make_bridge("a", seen)
        b.replay_pending()
        n = len(seen)
        assert n == 61
        shutil.copy(os.path.join(rec, "x.rec"), pc)          # now the PSP sends the same one
        b.replay_pending()
        assert len(seen) == n and os.listdir(pc) == ["done"]
        with open(os.path.join(pc, "x.rec"), "wb") as f:     # same name, other play: synced
            f.write(recording(30))
        b.replay_pending()
        assert len(seen) == n + 31
    finally:
        shutil.rmtree(d)


if __name__ == "__main__":
    for name, fn in sorted(globals().items()):
        if name.startswith("test_"):
            fn()
            print("  OK   ", name)
