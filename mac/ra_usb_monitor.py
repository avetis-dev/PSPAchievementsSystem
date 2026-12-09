#!/usr/bin/env python3
"""
RA Agent - USB test monitor (step 2).

Connects to usbhostfs_pc (which must already be running) on 127.0.0.1:10004,
the TCP side of USB async channel 4, and shows what the PSP sends:
  HELLO  - game, serial and RA hash
  DATA   - test packets, every frame; we count speed and lost packets
  STAT   - once per second from the PSP: how long its USB writes take
  PONG   - answer to our PING, gives the round-trip time PSP <-> Mac

Keys while running (type and press Enter):
  r 2048   - ask the PSP to send 2048-byte packets (64..4096)
  q        - quit
"""
import socket
import sys
import threading
import time

HOST, PORT = "127.0.0.1", 10004


def connect():
    print(f"Connecting to usbhostfs_pc on {HOST}:{PORT} ...")
    while True:
        try:
            s = socket.create_connection((HOST, PORT), timeout=3)
            s.settimeout(None)
            print("Connected. Waiting for the PSP (start a game with the plugin on).\n")
            return s
        except OSError:
            time.sleep(1)


class Monitor:
    def __init__(self, sock):
        self.sock = sock
        self.lock = threading.Lock()
        self.bytes = 0
        self.packets = 0
        self.lost = 0
        self.last_seq = None
        self.ping_sent = {}
        self.rtt_ms = None
        self.psp_stat = ""
        self.alive = True
        self.quit = False

    def send(self, text):
        try:
            self.sock.sendall(text.encode())
        except OSError:
            self.alive = False

    def handle(self, line):
        if line.startswith("DATA "):
            parts = line.split(" ", 3)
            try:
                seq = int(parts[1])
            except (IndexError, ValueError):
                return
            with self.lock:
                if self.last_seq is not None and seq > self.last_seq + 1:
                    self.lost += seq - self.last_seq - 1
                self.last_seq = seq
                self.packets += 1
        elif line.startswith("PONG"):
            try:
                n = int(line.split()[1])
                self.rtt_ms = (time.time() - self.ping_sent.pop(n)) * 1000
            except (IndexError, ValueError, KeyError):
                pass
        elif line.startswith("STAT"):
            self.psp_stat = line[5:]
        else:
            print(f"\n[PSP] {line}")

    def reader(self):
        buf = b""
        while self.alive:
            try:
                chunk = self.sock.recv(65536)
            except OSError:
                break
            if not chunk:
                break
            with self.lock:
                self.bytes += len(chunk)
            buf += chunk
            while b"\n" in buf:
                raw, buf = buf.split(b"\n", 1)
                self.handle(raw.decode("utf-8", "replace").rstrip("\r"))
        self.alive = False

    def pinger(self):
        n = 0
        while self.alive:
            n += 1
            self.ping_sent[n] = time.time()
            self.send(f"PING {n}\n")
            time.sleep(2)

    def keyboard(self):
        for cmd in sys.stdin:
            cmd = cmd.strip()
            if cmd == "q":
                self.quit = True
                self.alive = False
                self.sock.close()
                return
            if cmd.startswith("r "):
                self.send(f"RATE {cmd[2:].strip()}\n")

    def run(self):
        threading.Thread(target=self.reader, daemon=True).start()
        threading.Thread(target=self.pinger, daemon=True).start()
        threading.Thread(target=self.keyboard, daemon=True).start()
        while self.alive:
            time.sleep(1)
            with self.lock:
                kb = self.bytes / 1024
                pk, lost = self.packets, self.lost
                self.bytes = self.packets = 0
            rtt = f"{self.rtt_ms:.1f} ms" if self.rtt_ms is not None else "-"
            print(f"\r{kb:7.1f} KB/s | {pk:3d} packets/s | lost total: {lost} | ping: {rtt} | PSP: {self.psp_stat}   ",
                  end="", flush=True)
        print("\nConnection closed.")


if __name__ == "__main__":
    try:
        while True:
            m = Monitor(connect())
            m.run()
            if m.quit:
                break
            time.sleep(1)
    except KeyboardInterrupt:
        print("\nBye.")
