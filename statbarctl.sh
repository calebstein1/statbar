#!/bin/sh

STATBARCMD=~/.local/state/statbarcmd

if [ ! -p "$STATBARCMD" ]; then
	echo "Could not open statbar command interface" > /dev/stderr
	exit 1;
fi

case "$1" in
	reload-config) CMDBYTE="\x01" ;;
	reload-weather) CMDBYTE="\x02" ;;
	reload-mail) CMDBYTE="\x03" ;;
	reload-battery) CMDBYTE="\x04" ;;
	*)
		printf "Unknown command: %s\n" "$1" > /dev/stderr
		exit 1
	;;
esac

printf "$CMDBYTE" > "$STATBARCMD"

