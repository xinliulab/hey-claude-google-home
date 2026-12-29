"""Runs on the Mac: takes speech from the ESP32-S3 over the home Wi-Fi and answers "Hey Claude".

log.txt holds steps and times, never what was said. The talk itself is only in the session that Claude Code keeps.
"""
import os
import queue
import signal
import socket
import threading
import time

import numpy as np

import hey_claude as H
import settings

log = H.log
incoming = queue.Queue()
EXTRA = 0.5 + 0.83  # each speech brings half a second from before it, and the quiet that ended it


def reader(connection):
    """Keeps emptying the connection, so nothing piles up on the board while Claude is thinking."""
    connection.settimeout(10)
    n = 0
    try:
        while True:
            b = connection.recv(65536)
            if not b:
                break
            n += len(b)
            incoming.put((connection, b))
    except OSError as e:
        log("board went silent:", repr(e)[:60])
    connection.close()
    incoming.put((connection, None))
    log(f"board left after {n / 1e6:.1f} MB")


def door():
    s = socket.socket()
    s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    s.bind(("0.0.0.0", settings.PORT))
    s.listen(2)
    while True:
        c, address = s.accept()
        if not address[0].startswith(settings.HOME_NETWORK):  # home only
            c.close()
            continue
        log("board connected over Wi-Fi")
        c.setsockopt(socket.SOL_SOCKET, socket.SO_KEEPALIVE, 1)
        threading.Thread(target=reader, args=(c,), daemon=True).start()


class Later:
    """The speaker may be off now and come on later: keeps trying in the background, so nothing waits for it."""

    def __init__(self):
        self.speaker = None
        threading.Thread(target=self._look, daemon=True).start()

    def _look(self):
        while not self.speaker:
            try:
                socket.create_connection((settings.SPEAKER, 8009), 3).close()
                self.speaker = H.Speaker()
                log("speaker found")
            except Exception:
                time.sleep(5)

    def play(self, wav):
        if self.speaker:
            return self.speaker.play(wav)
        return log("the speaker is off; nothing was played")


class Stream:
    """Cuts what the board sends into items (see esp32/main/main.c):

    ("line", text)  ("sound", 256 samples)  ("end", None)  ("here", (microphone, loudness of the room in dB))
    A missing number means lost sound; it becomes silence.
    """

    def __init__(self):
        self.data = b""
        self.text = b""
        self.next = None
        self.lost = 0

    def add(self, data):
        self.data += data
        out = []
        while True:
            i = self.data.find(b"GH\xa5")
            before = max(0, len(self.data) - 2) if i < 0 else i
            if before:
                self.text += self.data[:before]
                self.data = self.data[before:]
                *whole, self.text = self.text.split(b"\n")
                out += [("line", line.decode("latin1").strip()) for line in whole]
            if i < 0 or len(self.data) < 8:
                return out
            kind = self.data[3]
            n = int.from_bytes(self.data[4:8], "little")
            if kind == 0x5B:
                if len(self.data) < 520:
                    return out
                gap = n - self.next if self.next is not None else 0
                if 0 < gap < 200:
                    self.lost += gap
                    out.append(("sound", np.zeros(256 * gap, "<i2")))
                out.append(("sound", np.frombuffer(self.data[8:520], "<i2")))
                self.next = n + 1
                self.data = self.data[520:]
            else:
                if kind == 0x5C:
                    out.append(("end", None))
                elif kind == 0x5D:
                    out.append(("here", (n >> 16, (n & 65535) / 100 - 90.3)))
                self.data = self.data[8:]


class Server:
    def __init__(self, talker):
        self.talker = talker
        talker.light = self.light
        self.board = None
        self.quiet_until = 0
        self.fresh()

    def fresh(self):
        """A new board, or the same one again."""
        self.stream = Stream()
        self.told = False
        self.forget()

    def forget(self):
        self.pieces = []
        self.have = self.checked = 0
        self.lit = False

    def light(self, code):
        try:
            if self.board:
                self.board.sendall(code.encode())
        except OSError:
            pass

    def line(self, text):
        if text.startswith("GHMIC"):
            log("board:", text)
        elif text.startswith("WAKE"):
            log('board heard "Hey Claude", certainty', text[5:])
        elif text.startswith("NEAR"):
            log('board: almost "Hey Claude", certainty', text[5:], "(0.21 needed)")
        elif text == "NOCLOCK" and time.time() > self.quiet_until:
            log("board is here, but the speaker has no power (no microphone clock)")
            self.quiet_until = time.time() + 30

    def speech(self):
        """One whole piece of speech has arrived. Returns True when it took long, so what came meanwhile is old."""
        x = np.concatenate(self.pieces)
        sure = self.lit
        self.forget()
        if len(x) / H.RATE - EXTRA < 0.24:  # a click
            if not self.talker.until:
                self.light("O")
            return False
        t = time.time()
        self.talker.handle(x, sure)
        return time.time() - t > 1.5

    def drop_old(self):
        """What came in while Claude was answering is old, also the speaker's own voice."""
        while not incoming.empty():
            c, b = incoming.get()
            if b is None or c is not self.board:
                incoming.put((c, b))
                break
        self.stream.data = b""
        self.stream.next = None

    def step(self):
        try:
            c, b = incoming.get(timeout=0.5)
        except queue.Empty:
            c, b = self.board, b""
        if c is not self.board:
            if b is None:
                return
            self.board = c
            self.fresh()
        if b is None:
            self.board = None
            self.forget()
            return
        for kind, value in self.stream.add(b):
            if kind == "line":
                self.line(value)
            elif kind == "here" and not self.told:
                self.told = True
                log(f"board listens: microphone {value[0] + 1}, room {value[1]:.0f} dB")
            elif kind == "sound":
                self.pieces.append(value)
                self.have += len(value)
            if (kind == "end" and self.pieces) or self.have > 15 * H.RATE:
                if self.speech():
                    self.drop_old()
                    break
        # Somebody is speaking: look for the name every 0.4 s, so the light comes at once.
        if self.have >= 0.6 * H.RATE and self.have - self.checked >= 0.42 * H.RATE and not self.lit:
            self.checked = self.have
            self.lit = self.talker.called(np.concatenate(self.pieces))
            if self.lit:
                self.light("W")
                log("light on")
        if self.talker.until and not self.pieces and time.time() > self.talker.until + 0.5:
            self.talker.until = 0
            self.light("O")  # nobody asked anything more


def stopped(number, _):
    log("stopped by", signal.Signals(number).name)
    os._exit(0)


def main():
    t = time.time()
    for s in (signal.SIGTERM, signal.SIGHUP, signal.SIGINT):
        if signal.getsignal(s) != signal.SIG_IGN:
            signal.signal(s, stopped)
    speaker = Later()
    server = Server(H.Talker(H.start_voice(), speaker))
    H.weather()
    threading.Thread(target=door, daemon=True).start()
    log(f"ready in {time.time() - t:.0f} s, waiting for the board")
    while True:
        server.step()


if __name__ == "__main__":
    main()
