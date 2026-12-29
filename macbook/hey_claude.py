"""The talk: one piece of speech in, and if it calls Claude, the answer goes to the speaker.

Sound is never saved and never leaves the house. Only the words after "Hey Claude", and a follow-up begun
within 6 seconds after an answer, go to Claude. Everything else is forgotten at once.

Test without a board and without a speaker:  venv/bin/python hey_claude.py sound.wav   (16 kHz, 16 bit)
"""
import io
import json
import re
import socket
import sys
import threading
import time
import urllib.parse
import urllib.request
import wave
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

import numpy as np

import parts
import settings

RATE = 16000
# "Claude" as speech recognition may write it, in English and in Chinese.
WAKE = re.compile(
    r"(?:\b(?:hey|hi|hay|hei)|嘿|嗨|黑)[\s,，.。!！、]*"
    r"(?:claude|cloud|claud|clode|klaud|clot|克劳德|克勞德|克劳|云)\w*[\s,，.。!！?？、:：]*",
    re.I,
)
# A greeting and one more English word, for a name that was heard first but got lost in the full sentence.
NAME = re.compile(
    r"^\W*(?:hey|hi|hay|hei|嘿|嗨|黑|喂)[\s,，.。!！、]*(?:[a-z]+(?=\W|[^\x00-\x7f]))?[\s,，.。!！?？、:：]*",
    re.I,
)
WEATHER = re.compile(
    "天气|气温|温度|多少度|下雨|下雪|冷不冷|热不热|穿什么|weather|temperature|rain|snow|cold|warm|hot", re.I
)
SKY = {
    0: "clear", 1: "mostly clear", 2: "partly cloudy", 3: "cloudy", 45: "fog", 48: "fog",
    51: "light drizzle", 53: "drizzle", 55: "drizzle", 61: "light rain", 63: "rain", 65: "heavy rain",
    80: "showers", 81: "showers", 82: "heavy showers", 95: "thunderstorm", 96: "thunderstorm", 99: "thunderstorm",
}


def log(*words):
    print(time.strftime("%H:%M:%S"), *words, flush=True)


def level(x):
    """Makes quiet speech louder, but at most 30 times."""
    peak = np.percentile(abs(x.astype(float)), 99.5) + 1
    return np.clip(x * min(30, 12000 / peak), -32768, 32767).astype("<i2").tobytes()


class Speaker:
    """The Google Home as a normal Google Cast speaker: it fetches the sound from this Mac."""

    def __init__(self):
        import pychromecast

        self.data = b""
        speaker = self

        class Handler(BaseHTTPRequestHandler):
            def do_GET(self):  # only to the speaker
                if self.client_address[0] != settings.SPEAKER:
                    return self.send_error(404)
                self.send_response(200)
                self.send_header("Content-Type", "audio/wav")
                self.send_header("Content-Length", str(len(speaker.data)))
                self.end_headers()
                self.wfile.write(speaker.data)

            def log_message(self, *a):
                pass

        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        s.connect((settings.SPEAKER, 8009))
        self.me = s.getsockname()[0]
        s.close()
        self.server = ThreadingHTTPServer((self.me, 0), Handler)
        threading.Thread(target=self.server.serve_forever, daemon=True).start()
        self.cast = pychromecast.get_chromecast_from_host((settings.SPEAKER, 8009, None, "Google Home", "Speaker"))
        self.cast.wait(timeout=10)
        self.count = 0

    def play(self, wav):
        """Plays to the end. Returns after how many seconds the sound began, or None."""
        self.data = wav
        self.count += 1
        w = wave.open(io.BytesIO(wav))
        seconds = w.getnframes() / w.getframerate()
        media = self.cast.media_controller
        t = time.time()
        media.play_media(f"http://{self.me}:{self.server.server_port}/{self.count}.wav", "audio/wav")
        media.block_until_active(10)
        began = None
        while time.time() - t < seconds + 12:
            status = media.status
            if status.player_state == "PLAYING" and began is None:
                began = time.time()
            if began and (status.player_state == "IDLE" or time.time() - began > seconds + 1):
                break
            if status.player_state == "IDLE" and status.idle_reason == "ERROR":
                return None
            time.sleep(0.05)
        return began and round(began - t, 1)


_weather = [0, ""]


def weather():
    """Today and the next two days from open-meteo.com, asked at most every half hour."""
    if time.time() - _weather[0] > 1800:
        query = urllib.parse.urlencode({
            "latitude": settings.LATITUDE, "longitude": settings.LONGITUDE, "timezone": settings.TIMEZONE,
            "current": "temperature_2m,weather_code", "forecast_days": 3,
            "daily": "temperature_2m_max,temperature_2m_min,precipitation_probability_max,weather_code",
        })
        try:
            d = json.load(urllib.request.urlopen("https://api.open-meteo.com/v1/forecast?" + query, timeout=6))
            now, day = d["current"], d["daily"]
            text = f"Weather in {settings.CITY} (Celsius): now {now['temperature_2m']}, {SKY.get(now['weather_code'], '')}. "
            for i in range(3):
                text += (
                    f"{day['time'][i]}: high {day['temperature_2m_max'][i]}, low {day['temperature_2m_min'][i]}, "
                    f"rain chance {day['precipitation_probability_max'][i]}%, {SKY.get(day['weather_code'][i], '')}. "
                )
            _weather[:] = [time.time(), text]
        except Exception as e:
            log("no weather:", repr(e)[:80])
    return _weather[1]


class Talker:
    def __init__(self, voice, speaker):
        self.voice = voice
        self.speaker = speaker
        self.claude = parts.Claude()
        self.claude.start()
        self.light = lambda code: None  # what the light on the board shows, see light.h
        self.until = 0  # up to this moment no "Hey Claude" is needed
        self.follow_up = False
        self.last_question = ""
        self.last_time = 0
        self.yes = voice.say(settings.CALLED) if speaker else None

    def called(self, x):
        """True as soon as the last two seconds hold "Hey Claude", while the person is still speaking."""
        return bool(WAKE.search(self.voice.hear(level(x[-2 * RATE:])).get("text", "")))

    def play(self, wav):
        if not self.speaker:
            return None
        if not isinstance(wav, bytes):
            return log("voice:", wav)
        try:
            return self.speaker.play(wav)
        except Exception as e:
            return log("speaker:", repr(e)[:120])

    def handle(self, x, sure=False):
        """sure: the name was already heard at the start; then the sentence counts even if the full text lost it."""
        heard = self.voice.hear(level(x))
        if "text" not in heard:
            return log("ears:", heard)
        text = heard["text"]
        match = WAKE.search(text)
        began = time.time() - len(x) / RATE
        no_name = False
        if match:
            question = text[match.end():].strip(" ,，.。")
        elif began < self.until and len(text) > 1:
            question = text
            no_name = self.follow_up
        elif sure and len(text) > 1:
            question = NAME.sub("", text, count=1).strip(" ,，.。")
            log("name heard first, then lost in the full text")
        else:
            self.light("O")
            return log(f"(sound for {len(x) / RATE:.1f} s, not to Claude)")
        while question and WAKE.match(question):
            question = question[WAKE.match(question).end():].strip(" ,，.。")
        self.until = 0

        if len(question) < 2:
            log("called; waiting for the question")
            self.light("S")
            self.play(self.yes)
            self.light("W")
            self.follow_up = False
            self.until = time.time() + 10
            return None

        log(f"question heard in {heard['took']:.1f} s", "(said without the name)" if no_name else "")
        self.light("T")
        t = time.time()
        ok, answer = self.claude.ask(self._prompt(question, no_name))
        if ok and answer.strip() in ("-", "−", "–"):
            self.follow_up = False
            self.light("O")
            return log("that was not meant for Claude")
        log(f"Claude answered in {time.time() - t:.1f} s" if ok else "Claude did not answer: " + answer[:200])
        if ok:
            self.last_question, self.last_time = question, time.time()
        if self.speaker:
            wav = self.voice.say(answer if ok else settings.NO_CLAUDE)
            self.light("S")
            after = self.play(wav)
            log(f"speaker started after {after} s; whole answer done {time.time() - t:.1f} s after the question")
        self.light("F")
        self.follow_up = True
        self.until = time.time() + 6
        return answer

    def _prompt(self, question, no_name):
        if time.time() - self.last_time > 600:
            self.last_question = ""  # only for the weather; Claude itself remembers the talk
        p = time.strftime("Now: %A %Y-%m-%d %H:%M.\n")
        if WEATHER.search(question + self.last_question):
            p += weather() + "\n"
        if no_name:
            p += (
                "Right after your last answer somebody in the room said the next words without calling your name. "
                "Normally they are meant for you: answer them. "
                "Only if they are clearly said to another person, answer just a minus sign: -\n"
            )
        return p + "Person: " + question


def start_voice(limit=120):
    voice = parts.Voice()
    r = voice.wait(limit)
    if "ready" not in r:
        sys.exit(f"voice not ready: {r}")
    return voice


if __name__ == "__main__":
    with wave.open(sys.argv[1]) as w:
        sound = np.frombuffer(w.readframes(w.getnframes()), "<i2").reshape(-1, w.getnchannels())[:, 0]
    print(Talker(start_voice(), None).handle(sound))
