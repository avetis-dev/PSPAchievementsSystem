"""
Install the plugin on a PSP's memory stick, the one that shows up on the
computer when the PSP is in USB mode (Settings -> USB Connection).

  - finds the memory stick (a drive or volume with a PSP folder in its root),
  - copies pspforxerabora.prx and usbhostfs.prx to SEPLUGINS/pspforxerabora/,
  - adds the game and pops lines to SEPLUGINS/PLUGINS.TXT (ARK), and to
    game.txt / pops.txt when they exist (PRO and ME firmwares), and turns off
    the lines of the old plugin (PSPAchievementsNG / PspAchievements).
    PLUGINS.TXT is backed up once as PLUGINS.TXT.bak.
  - if wanted, xmb.prx with its vsh line: the achievements in the XMB (ARK only).

The plugin files come from the release zip: SEPLUGINS/pspforxerabora/ next to
the windows, mac or linux folder.

Used by the Windows app's "Install on PSP" button, by the Mac app, and from a
terminal:   python3 psp_install.py            (finds the PSP)
            python3 psp_install.py /Volumes/PSP  (or a given folder)
            --xmb / --no-xmb: with or without the achievements in the XMB
"""
import os
import shutil
import string
import sys

HERE = os.path.dirname(sys.executable if getattr(sys, "frozen", False) else os.path.abspath(__file__))
FILES = ("pspforxerabora.prx", "usbhostfs.prx")
XMB_FILE = "xmb.prx"
PRX = "ms0:/SEPLUGINS/pspforxerabora/pspforxerabora.prx"
XMB_PRX = "ms0:/SEPLUGINS/pspforxerabora/xmb.prx"
OLD_PLUGINS = ("pspachievementsng.prx", "pspachievements.prx")


def plugin_files():
    """The folder that holds both .prx files to install, or None."""
    for d in (os.path.join(HERE, "..", "SEPLUGINS", "pspforxerabora"),
              os.path.join(HERE, "SEPLUGINS", "pspforxerabora"),
              os.path.join(HERE, "..", "..", "SEPLUGINS", "pspforxerabora")):
        if all(os.path.isfile(os.path.join(d, f)) for f in FILES):
            return os.path.abspath(d)
    # the source tree: the built plugin and usbhostfs.prx
    root = os.path.join(HERE, "..")
    a, b = os.path.join(root, "pspforxerabora.prx"), os.path.join(root, "third_party", "psplink", "usbhostfs.prx")
    if os.path.isfile(a) and os.path.isfile(b):
        return [os.path.abspath(a), os.path.abspath(b)]
    return None


def xmb_file(files=None):
    """xmb.prx to install, or None when this copy of the app does not have it."""
    files = files or plugin_files()
    if isinstance(files, list):
        tries = [os.path.join(os.path.dirname(files[0]), XMB_FILE), os.path.join(os.path.dirname(files[0]), "app", XMB_FILE)]
    else:
        tries = [os.path.join(files, XMB_FILE)] if files else []
    return next((p for p in tries if os.path.isfile(p)), None)


def _child(folder, name):
    """folder/name with the letter case that is already on the stick (FAT ignores case)."""
    try:
        for entry in os.listdir(folder):
            if entry.lower() == name.lower():
                return os.path.join(folder, entry)
    except OSError:
        pass
    return os.path.join(folder, name)


def _looks_like_psp(root):
    psp = _child(root, "PSP")
    if not os.path.isdir(psp):
        return False
    return any(os.path.isdir(_child(psp, d)) for d in ("GAME", "SAVEDATA", "SYSTEM", "COMMON", "THEME"))


def find_psp():
    """Roots of the memory sticks of connected PSPs (in USB mode)."""
    found = []
    if os.name == "nt":
        import ctypes
        try:
            mask = ctypes.windll.kernel32.GetLogicalDrives()
            system = os.environ.get("SystemDrive", "C:").upper()
            for i, letter in enumerate(string.ascii_uppercase):
                root = f"{letter}:\\"
                if mask & (1 << i) and f"{letter}:" != system and _looks_like_psp(root):
                    found.append(root)
        except (OSError, AttributeError):
            pass
    else:
        bases = ["/Volumes"] if sys.platform == "darwin" else []
        user = os.environ.get("USER", "")
        bases += [f"/media/{user}", f"/run/media/{user}", "/media", "/mnt"]
        for base in bases:
            try:
                names = os.listdir(base)
            except OSError:
                continue
            for n in names:
                root = os.path.join(base, n)
                if os.path.isdir(root) and _looks_like_psp(root) and root not in found:
                    found.append(root)
    return found


def describe(root):
    """'E:\\  PSP  (32.0 GB, 12.4 GB free)' for the choice list."""
    label = ""
    if os.name == "nt":
        try:
            import ctypes
            buf = ctypes.create_unicode_buffer(261)
            if ctypes.windll.kernel32.GetVolumeInformationW(root, buf, 261, None, None, None, None, 0):
                label = buf.value
        except (OSError, AttributeError):
            pass
    else:
        label = os.path.basename(root.rstrip("/"))
    try:
        u = shutil.disk_usage(root)
        size = f"{u.total / 1e9:.1f} GB, {u.free / 1e9:.1f} GB free"
    except OSError:
        size = ""
    has = " - plugin already there" if os.path.isfile(
        os.path.join(_child(_child(root, "SEPLUGINS"), "pspforxerabora"), "pspforxerabora.prx")) else ""
    text = root if os.name == "nt" else root
    if label and os.name == "nt":
        text += f"  {label}"
    return text + (f"  ({size})" if size else "") + has


def _decode(raw):
    """(text, encoding): other plugins' lines must come out byte for byte as they were,
    also when they are not UTF-8."""
    try:
        return raw.decode("utf-8-sig"), "utf-8"
    except UnicodeDecodeError:
        return raw.decode("latin-1"), "latin-1"


def _lines(text):
    """Splits at line ends only (str.splitlines also splits at bytes such as 0x85)."""
    lines = text.replace("\r\n", "\n").split("\n")
    return lines[:-1] if lines and not lines[-1] else lines


def _write(path, text, encoding):
    """In one step: a PSP unplugged half-way keeps the old file, not an empty one."""
    part = path + ".new"
    with open(part, "w", encoding=encoding, newline="") as f:
        f.write(text)
        f.flush()
        os.fsync(f.fileno())
    os.replace(part, path)


def _edit_plugins_txt(path, report, xmb=None):
    """ARK's SEPLUGINS/PLUGINS.TXT: our game and pops lines on, the old plugin's lines gone.
    xmb: True = the vsh line of xmb.prx on, False = gone, None = as it is."""
    want = {"game": f"game, {PRX}, on", "pops": f"pops, {PRX}, on"}
    lines, nl, enc = [], "\r\n", "utf-8"
    if os.path.isfile(path):
        with open(path, "rb") as f:
            raw = f.read()
        text, enc = _decode(raw)
        nl = "\r\n" if "\r\n" in text else "\n"
        lines = _lines(text)
        if not os.path.exists(path + ".bak"):
            with open(path + ".bak", "wb") as f:
                f.write(raw)
    out, have, removed, had_xmb = [], set(), 0, False
    for line in lines:
        low = line.strip().lower()
        if any(old in low for old in OLD_PLUGINS):
            removed += 1
            continue
        if xmb is not None and "pspforxerabora/xmb.prx" in low and low[:1] not in "#;/":
            if xmb and not had_xmb:
                out.append(f"vsh, {XMB_PRX}, on")
            had_xmb = True
            continue
        if "pspforxerabora.prx" in low:
            kind = low.split(",")[0].strip()
            if kind in want and kind not in have:
                out.append(want[kind])
                have.add(kind)
            continue                         # our lines in any other shape (wrong path, off): replaced
        out.append(line)
    added = [k for k in ("game", "pops") if k not in have]
    while out and not out[-1].strip():
        out.pop()
    for k in added:
        out.append(want[k])
    if xmb and not had_xmb:
        out.append(f"vsh, {XMB_PRX}, on")
    _write(path, nl.join(out) + nl, enc)
    report.append(f"PLUGINS.TXT: game and pops lines {'added' if added else 'checked'}"
                  + (f", {removed} line(s) of the old plugin removed" if removed else "") + ".")


def _edit_simple_txt(path, report):
    """PRO / ME firmwares: game.txt and pops.txt hold '<path> 1' lines."""
    with open(path, "rb") as f:
        text, enc = _decode(f.read())
    nl = "\r\n" if "\r\n" in text else "\n"
    out = [l for l in _lines(text)
           if "pspforxerabora.prx" not in l.lower() and not any(o in l.lower() for o in OLD_PLUGINS)]
    while out and not out[-1].strip():
        out.pop()
    out.append(f"{PRX} 1")
    _write(path, nl.join(out) + nl, enc)
    report.append(f"{os.path.basename(path)}: line added.")


def save_recordings(plugin_dir, report, dest=None):
    """Copies offline play that is not synced yet from the memory stick to this computer
    (host0/recordings: the bridge syncs it when the next game starts). The PSP keeps its own."""
    dest = dest or os.path.join(HERE, "host0", "recordings")
    folder = _child(plugin_dir, "rec")
    try:
        names = [n for n in os.listdir(folder) if n.lower().endswith(".rec")]
    except OSError:
        return
    saved = 0
    for n in sorted(names):
        try:
            os.makedirs(dest, exist_ok=True)
            part = os.path.join(dest, n + ".part")
            shutil.copyfile(os.path.join(folder, n), part)
            os.replace(part, os.path.join(dest, n))
            saved += 1
        except OSError as e:
            report.append(f"Could not copy the offline recording {n} ({e}). It is still on the PSP.")
    if saved:
        report.append(f"Offline play not synced yet: {saved} recording(s) copied to this computer. They sync when you start a game with the cable.")


def install(root, files=None, recordings=None, xmb=None):
    """Install on the memory stick at root. Returns (ok, list of report lines).
    xmb: True = also the achievements in the XMB, False = without (and off, if they were on),
    None = leave that part as it is (its file is renewed when it is there)."""
    report = []
    files = files or plugin_files()
    if not files:
        return False, ["The plugin files were not found: unzip the whole archive again (the SEPLUGINS folder must stay next to this program's folder)."]
    sources = files if isinstance(files, list) else [os.path.join(files, f) for f in FILES]
    if not os.path.isdir(root):
        return False, [f"{root} is not reachable."]
    try:
        sep = _child(root, "SEPLUGINS")
        dest = _child(sep, "pspforxerabora")
        os.makedirs(dest, exist_ok=True)
        save_recordings(dest, report, recordings)
        for src in sources:
            shutil.copyfile(src, os.path.join(dest, os.path.basename(src)))
        report.append(f"Copied pspforxerabora.prx and usbhostfs.prx to {dest}.")
        extra, there = xmb_file(files), _child(dest, XMB_FILE)
        if xmb and not extra:
            report.append("xmb.prx was not found next to the plugin: the achievements in the XMB are left out.")
            xmb = None
        if extra and (xmb or (xmb is None and os.path.isfile(there))):
            shutil.copyfile(extra, there)
        if xmb:                              # a start that did not get through earlier does not count any more
            for n in ("xmb.boot", "cup.bad"):
                p = _child(dest, n)
                if os.path.isfile(p):
                    os.remove(p)
        _edit_plugins_txt(_child(sep, "PLUGINS.TXT"), report, xmb)
        if xmb is not None:
            report.append("Achievements in the XMB: " + ("on (Game > Achievements)." if xmb else "off."))
        for name in ("game.txt", "pops.txt"):
            p = _child(sep, name)
            if os.path.isfile(p):
                _edit_simple_txt(p, report)
        old = _child(_child(_child(root, "PSP"), "SEPLUGINS"), "pspforxerabora")
        if os.path.isdir(old):
            report.append(f"Note: an old copy in {old} is not used by the PSP; you can delete that folder.")
        try:
            os.sync()
        except AttributeError:
            pass
    except OSError as e:
        report.append(f"Error: {e}")
        return False, report
    report.append("Done. Eject the PSP safely, leave USB mode and restart it.")
    return True, report


def main():
    """psp_install.py [--lang xx] [--find] [--xmb | --no-xmb] [folder]: --find only lists the PSPs found."""
    args = sys.argv[1:]
    code, xmb = "", None
    for flag, value in (("--xmb", True), ("--no-xmb", False)):
        if flag in args:
            args.remove(flag)
            xmb = value
    if "--lang" in args:
        i = args.index("--lang")
        code = args[i + 1] if i + 1 < len(args) else ""
        del args[i:i + 2]
    try:
        sys.path.insert(0, HERE)
        import lang
        lang.set_lang(code)
        tr = lang.tr
    except Exception:  # noqa: BLE001  (lang.py missing: English)
        tr = None
    if "--ask-xmb" in args:                  # the question, for the Mac's window; nothing when there is no xmb.prx
        print(tr("inst_xmb") if tr and xmb_file() else "")
        return 0
    if "--find" in args:
        print("\n".join(find_psp()))
        return 0
    if "--list" in args:                    # root<TAB>description, for the Mac's choice list
        print("\n".join(f"{r}\t{describe(r)}" for r in find_psp()))
        return 0
    roots = args or find_psp()
    if not roots:
        print(tr("inst_connect") if tr else "No PSP found. On the PSP open Settings -> USB Connection, then try again.")
        return 1
    root = roots[0]
    if len(roots) > 1:                       # a terminal (Linux): let the user pick
        for i, r in enumerate(roots, 1):
            print(f"{i}. {describe(r)}")
        try:
            pick = int(input("Which PSP? Number: ").strip())
            root = roots[pick - 1]
        except (ValueError, IndexError, EOFError):
            print("No PSP chosen.")
            return 1
    if xmb is None and xmb_file() and sys.stdin.isatty():
        question = tr("inst_xmb") if tr else "Also add your achievements to the PSP's menu (XMB)?"
        try:
            xmb = input(question + "\n[y/n] ").strip().lower()[:1] in ("y", "s", "j", "t", "д")
        except EOFError:
            pass
    ok, report = install(root, xmb=xmb)
    if tr:
        print((tr("inst_ok") + "\n\n" + "\n".join(report[:-1])) if ok else (tr("inst_fail") + "\n\n" + "\n".join(report)))
    else:
        print("\n".join(report))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
