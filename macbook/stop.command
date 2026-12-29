#!/bin/zsh
cd "$(dirname "$0")"
pgrep -qf "^/bin/zsh \./keep_running" && touch stop
pkill -f "[p]ython -u hey_server.py"
echo "Hey Claude has stopped. You can close this window."
