#!/bin/zsh
# Keeps hey_server.py running: starts it again when it ends, until stop.command.
cd "$(dirname "$0")"
while [[ ! -f stop ]]; do
  tail -n 2000 log.txt > log.old 2>/dev/null; mv log.old log.txt 2>/dev/null
  caffeinate -i venv/bin/python -u hey_server.py >> log.txt 2>&1 < /dev/null
  [[ -f stop ]] || sleep 3
done
rm -f stop
