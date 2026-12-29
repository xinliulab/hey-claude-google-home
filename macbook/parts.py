"""Two helpers: Claude (text in, text out), and the ears and voice (sound in, text out, and back)."""
import base64
import json
import os
import queue
import shutil
import subprocess
import sys
import threading
import time

import settings

HERE = os.path.dirname(os.path.abspath(__file__))
RULES = (
    f"You answer questions spoken to a small speaker at home in {settings.CITY}. "
    "The words come from speech recognition and may contain small mistakes. "
    "Reply in the language of the question, in one or two short spoken sentences, plain words, no lists, no markdown, no links. "
    "Answer only what was asked. "
    "In Chinese give temperatures only in Celsius, in English only in Fahrenheit. "
    "Use web search only when the answer changes over time, such as weather or news."
)


class Claude:
    """One Claude Code CLI that stays open, so it remembers what was said until it is closed.

    Each opening is a new session. Only web search is allowed: a voice in the room must not be able
    to change files or send anything.
    """

    def __init__(self):
        self.process = None
        self.lines = None
        self.lock = threading.Lock()

    def start(self):
        self.stop()
        program = shutil.which("claude") or os.path.expanduser("~/.local/bin/claude")
        folder = os.path.join(HERE, "empty")  # an empty folder: nothing there for Claude to read
        os.makedirs(folder, exist_ok=True)
        env = {k: v for k, v in os.environ.items() if not k.upper().startswith(("CLAUDE", "ANTHROPIC"))}
        self.process = subprocess.Popen(
            [
                program, "-p",
                "--input-format", "stream-json", "--output-format", "stream-json", "--verbose",
                "--model", settings.MODEL, "--effort", settings.EFFORT,
                "--tools", "WebSearch", "--allowedTools", "WebSearch",
                "--strict-mcp-config", "--setting-sources", "", "--system-prompt", RULES,
            ],
            stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
            text=True, encoding="utf8", bufsize=1, cwd=folder, env=env,
        )
        self.lines = queue.Queue()
        threading.Thread(target=self._read, args=(self.process, self.lines), daemon=True).start()

    @staticmethod
    def _read(process, lines):
        for line in process.stdout:
            lines.put(line)
        lines.put(None)

    def stop(self):
        if self.process and self.process.poll() is None:
            self.process.kill()
        self.process = None

    def _ask_once(self, text, limit):
        if not self.process or self.process.poll() is not None:
            self.start()
        end = time.time() + limit
        last = ""
        message = {"type": "user", "message": {"role": "user", "content": [{"type": "text", "text": text}]}}
        try:
            self.process.stdin.write(json.dumps(message) + "\n")
            self.process.stdin.flush()
        except OSError as e:
            last = repr(e)
        while True:
            try:
                line = self.lines.get(timeout=max(0.1, end - time.time()))
            except queue.Empty:
                self.stop()
                return False, f"no answer in {limit} s"
            if line is None:
                self.stop()
                return False, last or "Claude ended"
            try:
                d = json.loads(line)
            except ValueError:
                last = line.strip()
                continue
            if d.get("type") == "result":
                if d.get("is_error"):
                    return False, str(d.get("result") or d.get("errors") or d.get("subtype"))
                return True, (d.get("result") or "").strip()

    def ask(self, text, limit=150):
        """Returns (True, answer) or (False, reason)."""
        with self.lock:
            result = self._ask_once(text, limit)
            if not result[0]:  # once more with a freshly opened Claude
                self.stop()
                result = self._ask_once(text, limit)
            return result


class Voice:
    """Talks to voice.py, which keeps the two speech models loaded."""

    def __init__(self):
        self.process = subprocess.Popen(
            [sys.executable, "-u", os.path.join(HERE, "voice.py")],
            stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=open(os.path.join(HERE, "voice.log"), "wb"),
        )
        self.answers = queue.Queue()
        threading.Thread(target=self._read, daemon=True).start()

    def _read(self):
        for line in self.process.stdout:
            self.answers.put(json.loads(line))
        self.answers.put({"error": "the voice program stopped, see voice.log"})

    def _send(self, message):
        self.process.stdin.write((json.dumps(message) + "\n").encode())
        self.process.stdin.flush()

    def wait(self, limit):
        try:
            return self.answers.get(timeout=limit)
        except queue.Empty:
            return {"error": "the voice program took too long"}

    def hear(self, pcm, limit=20):
        """16 kHz, 16-bit sound in; {"text": ...} out."""
        self._send({"hear": base64.b64encode(pcm).decode()})
        return self.wait(limit)

    def say(self, text, limit=60):
        """Text in, the bytes of a WAV file out (or {"error": ...})."""
        self._send({"text": text})
        r = self.wait(limit)
        return base64.b64decode(r["wav"]) if "wav" in r else r
