"""Speech on the Mac, started by parts.py: one line of JSON in, one line of JSON out.

{"hear": base64 of 16 kHz 16-bit sound}  ->  {"text": ...}
{"text": ...}                            ->  {"wav": base64 of a WAV file}
"""
import base64
import io
import json
import os
import sys
import time

import numpy as np
import soundfile as sf

out = os.fdopen(os.dup(1), "w", buffering=1)
os.dup2(2, 1)  # messages of the libraries must not mix with the answers

import mlx.core as mx  # noqa: E402
from mlx_audio.stt.utils import load_model as load_ear  # noqa: E402
from mlx_audio.tts.utils import load_model as load_mouth  # noqa: E402

import settings  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))
SOUND = os.path.join(HERE, os.path.expanduser(settings.VOICE_SOUND))
WORDS = open(os.path.join(HERE, os.path.expanduser(settings.VOICE_TEXT)), encoding="utf-8").read().strip()


def answer(**result):
    out.write(json.dumps(result) + "\n")


def hear(data):
    x = np.frombuffer(base64.b64decode(data), "<i2").astype(np.float32) / 32768
    return ear.generate(mx.array(x)).text.strip()


def say(text):
    text = text[:400]
    language = "chinese" if any("\u4e00" <= c <= "\u9fff" for c in text) else "english"
    parts, rate = [], 24000
    for g in mouth.generate(text=text, ref_audio=SOUND, ref_text=WORDS, lang_code=language, max_tokens=900):
        parts.append(np.array(g.audio))
        rate = getattr(g, "sample_rate", rate)
    b = io.BytesIO()
    sf.write(b, np.clip(np.concatenate(parts), -1, 1), rate, format="WAV")
    return base64.b64encode(b.getvalue()).decode()


mouth = load_mouth(settings.MOUTH)
ear = load_ear(settings.EAR)
ear.generate(mx.zeros(16000))  # the first run is slow, so do it now
answer(ready=1)
for line in sys.stdin:
    try:
        t = time.time()
        q = json.loads(line)
        if "hear" in q:
            answer(text=hear(q["hear"]), took=round(time.time() - t, 2))
        else:
            answer(wav=say(q["text"]), took=round(time.time() - t, 2))
    except Exception as e:
        answer(error=repr(e)[:200])
