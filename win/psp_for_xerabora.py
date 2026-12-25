"""
PSP for xeRAbora for Windows: one small window that starts everything.

It starts the xeRAbora client (xerabora.exe) if it is not running yet, the
USB link (usbhostfs_pc.exe, next to this program) and the bridge, which runs
inside this program. The window shows the last events and has five buttons:
Install on PSP, Log, Test notification, xeRAbora page and Stop. Stop (or closing the window)
turns off what this program started.

Built into "PSP for xeRAbora.exe" by PyInstaller (see .github/workflows).
"""
import os
import queue
import subprocess
import sys
import threading
import time
import webbrowser

import tkinter as tk
from tkinter import messagebox

HERE = os.path.dirname(sys.executable if getattr(sys, "frozen", False) else os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "mac"))   # running from the source tree

import lang                     # noqa: E402
import psp_install              # noqa: E402
import ra_bridge as rb          # noqa: E402
from lang import tr             # noqa: E402

APP = "PSP for xeRAbora"
LOGS = os.path.join(HERE, "logs")
HOST0 = os.path.join(HERE, "host0")
NO_WINDOW = 0x08000000          # CREATE_NO_WINDOW
CLIENT_PAGE = "http://127.0.0.1:18280/"

BG, CARD, INK, SOFT, GOLD, BLUE = "#0a1020", "#141c30", "#e8ecf5", "#aeb8d0", "#e0a526", "#3d8bff"


def find_client():
    home = os.path.expanduser("~")
    for c in (os.path.join(HERE, "xerabora.exe"), os.path.join(HERE, "..", "xerabora.exe"),
              os.path.join(home, "Downloads", "xerabora.exe"), os.path.join(home, "Desktop", "xerabora.exe")):
        if os.path.isfile(c):
            return os.path.abspath(c)
    return None


def running(image):
    try:
        out = subprocess.run(["tasklist", "/FI", f"IMAGENAME eq {image}", "/NH"], capture_output=True,
                             text=True, creationflags=NO_WINDOW, timeout=5).stdout
        return image.lower() in out.lower()
    except (OSError, subprocess.SubprocessError):
        return False


def kill(image):
    subprocess.run(["taskkill", "/F", "/IM", image], capture_output=True, creationflags=NO_WINDOW)


class LogSink:
    """Takes the bridge's print() output: into logs\\bridge.log and the window."""

    def __init__(self, path, q):
        self.f = open(path, "a", encoding="utf-8", buffering=1)
        self.q = q

    def write(self, text):
        self.f.write(text)
        for line in text.splitlines():
            if line.strip():
                self.q.put(("log", line.strip()))
        return len(text)

    def flush(self):
        self.f.flush()


class App:
    def __init__(self):
        lang.set_lang("")
        os.makedirs(LOGS, exist_ok=True)
        os.makedirs(os.path.join(HOST0, "recordings"), exist_ok=True)
        self.q = queue.Queue()
        self.procs = []
        self.started_client = False

        self.root = tk.Tk()
        self.root.title(APP)
        self.root.configure(bg=BG)
        self.root.geometry("680x380")
        self.root.minsize(600, 320)
        self.root.protocol("WM_DELETE_WINDOW", self.stop)
        try:
            self.root.iconbitmap(os.path.join(HERE, "app.ico"))
        except tk.TclError:
            pass

        title = tk.Frame(self.root, bg=BG)
        title.pack(fill="x", padx=18, pady=(16, 4))
        for text, color in (("PSP for xe", INK), ("R", BLUE), ("A", GOLD), ("bora", INK)):
            tk.Label(title, text=text, fg=color, bg=BG, font=("Segoe UI", 18, "bold")).pack(side="left")
        tk.Frame(self.root, bg=GOLD, height=3).pack(fill="x", padx=18)

        self.status = tk.Label(self.root, text=tr("win_waiting_psp"), fg=INK, bg=BG, anchor="w",
                               justify="left", wraplength=520, font=("Segoe UI", 11))
        self.status.pack(fill="x", padx=18, pady=(12, 2))
        self.event = tk.Label(self.root, text="", fg=GOLD, bg=BG, anchor="w", justify="left",
                              wraplength=520, font=("Segoe UI", 11, "bold"))
        self.event.pack(fill="x", padx=18)

        self.lines = tk.Text(self.root, height=8, bg=CARD, fg=SOFT, relief="flat", wrap="word",
                             font=("Consolas", 9), highlightthickness=0, padx=8, pady=6)
        self.lines.pack(fill="both", expand=True, padx=18, pady=10)
        self.lines.configure(state="disabled")

        buttons = tk.Frame(self.root, bg=BG)
        buttons.pack(fill="x", padx=18, pady=(0, 14))
        tk.Button(buttons, text=tr("btn_install"), command=self.install, bg=BLUE, fg=INK, activebackground=INK,
                  relief="flat", padx=10, pady=4).pack(side="left", padx=(0, 8))
        for key, cmd in (("btn_log", self.open_log), ("btn_test", self.test),
                         ("btn_client", lambda: webbrowser.open(CLIENT_PAGE))):
            tk.Button(buttons, text=tr(key), command=cmd, bg=CARD, fg=INK, activebackground=BLUE,
                      relief="flat", padx=10, pady=4).pack(side="left", padx=(0, 8))
        tk.Button(buttons, text=tr("btn_stop"), command=self.stop, bg=GOLD, fg=BG, activebackground=INK,
                  relief="flat", padx=12, pady=4).pack(side="right")

        self.root.after(200, self.start)
        self.root.after(250, self.pump)

    # ---- start and stop
    def start(self):
        usb = os.path.join(HERE, "usbhostfs_pc.exe")
        if not os.path.isfile(usb):
            messagebox.showerror(APP, tr("win_no_usb"))
            self.root.destroy()
            return
        client = find_client()
        if not running("xerabora.exe"):
            if client is None:
                messagebox.showerror(APP, tr("win_no_client"))
                self.root.destroy()
                return
            log = open(os.path.join(LOGS, "xerabora.log"), "a")
            self.procs.append(subprocess.Popen([client], cwd=os.path.dirname(client), stdout=log,
                                               stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL,
                                               creationflags=NO_WINDOW))
            self.started_client = True

        kill("usbhostfs_pc.exe")    # a leftover from an earlier run holds the PSP
        log = open(os.path.join(LOGS, "usbhostfs.log"), "w")
        # "host0", relative to cwd: usbhostfs_pc is a Cygwin program and does not
        # understand a Windows path such as C:\\...\\host0 (it would glue it to its cwd)
        self.usb = subprocess.Popen([usb, "host0"], cwd=HERE, stdout=log, stderr=subprocess.STDOUT,
                                    stdin=subprocess.DEVNULL, creationflags=NO_WINDOW)
        self.procs.append(self.usb)

        sink = LogSink(os.path.join(LOGS, "bridge.log"), self.q)
        sys.stdout = sys.stderr = sink
        rb.LOG_MODE = True
        rb.RECORDINGS_DIR = os.path.join(HOST0, "recordings")
        rb.NOTIFY_HOOK = lambda title, text, sound: self.q.put(("event", text, sound))
        threading.Thread(target=rb.serve, daemon=True).start()

        self.status.configure(text=tr("win_running") + "\n" + tr("win_driver_hint"))
        self.root.after(2000, self.watch_usb)

    def watch_usb(self):
        if self.usb.poll() is not None:
            self.status.configure(text=tr("win_usb_stopped"))
            return
        self.root.after(2000, self.watch_usb)

    def stop(self):
        for p in self.procs:
            try:
                p.terminate()
            except OSError:
                pass
        kill("usbhostfs_pc.exe")
        if self.started_client:
            kill("xerabora.exe")
        self.root.destroy()

    # ---- buttons
    def install(self):
        """A small window: the PSPs found (in USB mode), pick one, Install."""
        win = tk.Toplevel(self.root)
        win.title(tr("btn_install"))
        win.configure(bg=BG)
        win.transient(self.root)
        win.grab_set()
        tk.Label(win, text=tr("inst_pick"), fg=INK, bg=BG, justify="left", wraplength=480,
                 font=("Segoe UI", 10)).pack(fill="x", padx=16, pady=(14, 6))
        box = tk.Listbox(win, height=5, bg=CARD, fg=INK, selectbackground=BLUE, relief="flat",
                         font=("Segoe UI", 10), activestyle="none", highlightthickness=0)
        box.pack(fill="both", expand=True, padx=16)
        roots = []

        def refresh():
            roots[:] = psp_install.find_psp()
            box.delete(0, "end")
            for r in roots:
                box.insert("end", psp_install.describe(r))
            if roots:
                box.selection_set(0)
            else:
                box.insert("end", tr("inst_none"))

        def go():
            sel = box.curselection()
            if not roots or not sel:
                return
            root = roots[sel[0]]
            xmb = messagebox.askyesno(APP, tr("inst_xmb"), parent=win) if psp_install.xmb_file() else None
            ok, report = psp_install.install(root, xmb=xmb)
            print("Install on PSP: " + " | ".join(report))
            win.destroy()
            if ok:
                messagebox.showinfo(APP, tr("inst_ok") + "\n\n" + "\n".join(report[:-1]))
            else:
                messagebox.showerror(APP, tr("inst_fail") + "\n\n" + "\n".join(report))

        row = tk.Frame(win, bg=BG)
        row.pack(fill="x", padx=16, pady=12)
        tk.Button(row, text=tr("inst_refresh"), command=refresh, bg=CARD, fg=INK, relief="flat",
                  padx=10, pady=4).pack(side="left")
        tk.Button(row, text=tr("btn_install"), command=go, bg=BLUE, fg=INK, relief="flat",
                  padx=12, pady=4).pack(side="right")
        win.geometry("540x260")
        refresh()

    def open_log(self):
        try:
            os.startfile(os.path.join(LOGS, "bridge.log"))
        except OSError:
            os.startfile(LOGS)

    def test(self):
        if rb.CURRENT is not None:
            threading.Thread(target=rb.CURRENT.test_notice, daemon=True).start()

    # ---- events from the bridge
    def pump(self):
        try:
            while True:
                item = self.q.get_nowait()
                if item[0] == "log":
                    self.lines.configure(state="normal")
                    self.lines.insert("end", item[1] + "\n")
                    if int(self.lines.index("end-1c").split(".")[0]) > 300:
                        self.lines.delete("1.0", "50.0")
                    self.lines.see("end")
                    self.lines.configure(state="disabled")
                else:
                    _, text, sound = item
                    self.event.configure(text=text)
                    if sound:
                        rb_sound()
                        self.flash()
        except queue.Empty:
            pass
        self.root.after(250, self.pump)

    def flash(self):
        try:
            import ctypes
            ctypes.windll.user32.FlashWindow(int(self.root.wm_frame(), 16), True)
        except Exception:  # noqa: BLE001
            pass

    def run(self):
        self.root.mainloop()


def rb_sound():
    try:
        import winsound
        winsound.MessageBeep(winsound.MB_ICONASTERISK)
    except Exception:  # noqa: BLE001
        pass


if __name__ == "__main__":
    App().run()
