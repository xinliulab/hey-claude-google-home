"""Change these lines to fit your home. Nothing else on the Mac needs editing."""

# The Google Home: its IP address (Google Home app > the speaker > settings > device information).
SPEAKER = "192.168.1.50"

# Only boards on your own network may connect: the first three numbers of your home addresses.
HOME_NETWORK = "192.168.1."

# Must be the same number as MAC_PORT in esp32/main/config.h.
PORT = 8797

# For questions about the weather.
CITY = "New York"
LATITUDE, LONGITUDE = 40.71, -74.01
TIMEZONE = "America/New_York"

# Claude Code, signed in with your own account.
MODEL = "claude-opus-5-6"
EFFORT = "xhigh"

# Speech models. They run on the Mac, without the internet.
EAR = "mlx-community/Qwen3-ASR-1.7B-8bit"
MOUTH = "mlx-community/Qwen3-TTS-12Hz-1.7B-Base-8bit"

# The voice of the answers: a clean recording of a few seconds, and the words spoken in it.
# Use your own voice, or one you have permission to use.
VOICE_SOUND = "voice.wav"
VOICE_TEXT = "voice.txt"

# What the speaker says when you only call its name, and when Claude cannot be reached.
CALLED = "Yes?"
NO_CLAUDE = "I cannot reach Claude right now."
