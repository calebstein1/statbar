#!/bin/sh

STATBARCMD=~/.local/state/statbarcmd

show_help()
{
	echo "statbarctl help"
	echo "\nstatbarctl is used to control aspects of a running statbar instance"
	echo "statbar must be running for this program to be useful"
	echo "\nUsage:"
	echo "\tstatbarctl reload-weather: refresh the weather module"
	echo "\tstatbarctl reload-mail: refresh the mail module"
	echo "\tstatbarctl reload-battery: refresh the battery module"
	echo "\tstatbarctl help: show this message"
}

if [ ! -p "$STATBARCMD" ]; then
	echo "Could not open statbar command interface" > /dev/stderr
	exit 1;
fi

if [ -z "$1" ]; then
	show_help;
	exit 0;
fi

case "$1" in
	reload-weather) CMDBYTE="\x02" ;;
	reload-mail) CMDBYTE="\x03" ;;
	reload-battery) CMDBYTE="\x04" ;;
	help)
		show_help
		exit 0;
	;;
	*)
		printf "Unknown command: %s\n" "$1" > /dev/stderr
		exit 1
	;;
esac

printf "$CMDBYTE" > "$STATBARCMD"

