#!/bin/sh
# Launch an app and wait for it to leave. Runs on the device, not on the host.
#
#   waitapp.sh <bundle id> <seconds> [executable name]
#
# Prints the seconds it survived, `alive` if it was still running at the timeout, or
# `never started` if no process appeared.
set -u
bundle=$1
timeout=$2
exe=${3:-}
# Created by the host to end the watch early; see the loop at the bottom.
stop=/var/mobile/waitapp.stop
rm -f "$stop"

apps() {
	ps axo pid,comm | awk '/\/Bundle\/Application\//{print $1}'
}

# The caller does not have to know the executable's name. It used to be passed in from the
# extracted .app, so a host without one left this empty, nothing was killed, and every run with
# an app already on screen reported `never started` -- the same wrong answer a locked screen
# gives. An installed bundle's executable is named after its directory, so the bundle id is
# enough to find it.
# Matched with grep rather than plutil: this device's plutil cannot write to stdout ("setting
# output file is not supported"), and a bundle id is a plain string inside a binary plist anyway.
if [ -z "$exe" ]; then
	for p in /var/containers/Bundle/Application/*/*.app; do
		[ -f "$p/Info.plist" ] || continue
		if grep -aqF "$bundle" "$p/Info.plist"; then
			exe=$(basename "${p%.app}")
			break
		fi
	done
fi

# Any previous instance has to go: while one is running, uiopen only foregrounds it, no new
# process appears, and the run reads as never started. The path is matched against the whole line
# after the pid, not awk's second field: "Ice Cubes.app/Ice Cubes" has spaces, and an instance
# matched by its first word only was left running on the old layer.
if [ -n "$exe" ]; then
	for p in $(ps axo pid,comm | awk -v e="/$exe.app/$exe" '{pid = $1; sub(/^ *[0-9]+ /, "")}
	                                                       index($0, e) {print pid}'); do
		kill -9 "$p" 2>/dev/null
	done
	sleep 1
fi

# An installed app's executable is named after the bundle, not after its identifier, so there
# is nothing in the process list to match a bundle id against: the pid is found by difference.
before=" $(apps | tr '\n' ' ') "
# oslift_launch first: uiopen goes through the foreground path, which SpringBoard refuses at the
# lock screen with FBSOpenApplicationErrorDomain code 7, and every respring leaves the device
# there. The failure is silent and reads here as `never started`, which is how a locked screen
# comes to look like a broken build.
if [ -x /var/jb/usr/bin/oslift_launch ]; then
	/var/jb/usr/bin/oslift_launch "$bundle" >/dev/null 2>&1
else
	uiopen --bundleid "$bundle" >/dev/null 2>&1
fi

pid=
i=0
while [ "$i" -lt 10 ]; do
	for p in $(apps); do
		case "$before" in
		*" $p "*) ;;
		*) pid=$p; break ;;
		esac
	done
	[ -n "$pid" ] && break
	i=$((i + 1))
	sleep 1
done
if [ -z "$pid" ]; then
	echo "never started"
	exit 0
fi

# Liveness is the pid being in the list, not its state: every lifted app shows up as `T`,
# because the jailbreak marks it debugged, so treating that as stopped reports a running app
# as dead.
i=0
while [ "$i" -lt "$timeout" ]; do
	sleep 1
	i=$((i + 1))
	if ! ps axo pid,stat | awk -v p="$pid" '$1 == p {s = $2} END {exit s == "" || s ~ /^Z/}'; then
		echo "$i"
		exit 0
	fi
	# The host has seen what it waited for -- the document opened and took ink -- and says so with
	# this file, so the rest of the timeout is not spent watching an app it has just driven.
	[ -e "$stop" ] && break
done
echo alive
