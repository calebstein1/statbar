#!/bin/sh

STATBARTIMER=~/.local/state/statbartimer

show_help()
{
	echo "stimer help"
	echo "\nstimer is used to set the statbar timer widget"
	echo "statbar must be running for this program to be useful"
	echo "\nUsage:"
	echo "\tstimer <time>: count down from <time> in the status bar"
}

if [ ! -p "$STATBARTIMER" ]; then
	echo "Could not open statbar timer" > /dev/stderr
	exit 1;
fi

if [ -z "$1" ]; then
	show_help;
	exit 0;
fi

echo "$1" > "$STATBARTIMER"

