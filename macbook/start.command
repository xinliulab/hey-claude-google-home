#!/bin/zsh
# Starts "Hey Claude" if it is not running, then shows what it is doing.
# Closing this window does not stop the program; stop.command does.
cd "$(dirname "$0")"; touch log.txt; rm -f stop
pgrep -qf "^/bin/zsh \./keep_running" || perl -MPOSIX -e 'POSIX::setsid(); exec @ARGV' ./keep_running.sh > /dev/null 2>&1 < /dev/null &!
tail -n 40 -F log.txt
