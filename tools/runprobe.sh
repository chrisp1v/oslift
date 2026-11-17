#!/bin/bash
# Signs a probe, puts it on the device and runs it.
#
#   tools/runprobe.sh <local binary> [arguments...]
#
# The device comes from the same environment cycle.sh uses: OSLIFT_HOST, OSLIFT_PORT,
# OSLIFT_USER, OSLIFT_PASS.
#
# OSLIFT_PROBE_ENV prefixes the remote command. A probe that dlopens the pack needs
# OSLIFT_PROBE_ENV=pack, which supplies the stand-in search paths the pack is linked against --
# without them its dlopen fails on libswiftSynchronization, which iOS 17.0 does not have. It is
# opt-in because a probe asking what this OS is really missing must not see the stand-ins.
#
# OSLIFT_PROBE_DIR puts the probe in that directory on the device, written as the ssh user,
# instead of in /var/jb/usr/bin by way of /var/mobile: for a probe run on a device someone else
# is using, whose package-owned paths are not the probe's to write. It has to be one the
# jailbreak trusts as well; /var/jb/var/mobile/fwd runs probes, as tools/fwdprobe/run.py does.
set -u

HOST=${OSLIFT_HOST:-127.0.0.1}
PORT=${OSLIFT_PORT:-2222}
USER=${OSLIFT_USER:-mobile}
PASS=${OSLIFT_PASS:-alpine}
REMOTE_BIN=${OSLIFT_PROBE_DIR:-/var/jb/usr/bin}

if [ $# -lt 1 ]; then
	echo "usage: runprobe.sh <local binary> [arguments...]" >&2
	exit 2
fi
LOCAL=$1
shift
NAME=$(basename "$LOCAL")

if [ ! -f "$LOCAL" ]; then
	echo "no such binary: $LOCAL" >&2
	exit 2
fi

# A probe that needs an entitlement keeps it next to its source as <name>.entitlements. It has to
# be applied on the device as well as here, because the signature the kernel checks is the one of
# the file that is executed, and the re-sign below would otherwise strip it.
ENT=
for candidate in "$LOCAL.entitlements" "$(dirname "$0")/$NAME.entitlements"; do
	if [ -f "$candidate" ]; then
		ENT=$candidate
		break
	fi
done

OPTS=(-o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR)

ssh_run() {
	sshpass -p "$PASS" ssh -p "$PORT" "${OPTS[@]}" "$USER@$HOST" "$@"
}

# An empty prompt: sudo's own ends without a newline and runs into the first line of output.
ssh_sudo() {
	ssh_run "echo '$PASS' | sudo -S -p '' sh -c '$1' 2>&1"
}

if [ -n "$ENT" ]; then
	ldid "-S$ENT" "$LOCAL" 2>/dev/null
else
	ldid -S "$LOCAL" 2>/dev/null
fi

STAGE=/var/mobile
if [ -n "${OSLIFT_PROBE_DIR:-}" ]; then
	STAGE=$REMOTE_BIN
	ssh_run "mkdir -p $REMOTE_BIN" </dev/null || exit 1
fi
sshpass -p "$PASS" scp -P "$PORT" "${OPTS[@]}" "$LOCAL" "$USER@$HOST:$STAGE/$NAME" \
	>/dev/null || exit 1
SIGN="ldid -S"
if [ -n "$ENT" ]; then
	sshpass -p "$PASS" scp -P "$PORT" "${OPTS[@]}" "$ENT" \
		"$USER@$HOST:$STAGE/$NAME.entitlements" >/dev/null || exit 1
	SIGN="ldid -S$STAGE/$NAME.entitlements"
fi

# Three things, each of which cost a round trip to learn: a binary has to be ad-hoc signed, its
# cdhash has to be in the jailbreak's dynamic trustcache (rebuilt every boot), and it has to run
# from a directory the jailbreak trusts -- the same binary in /var/mobile is SIGKILLed silently.
# It is signed again after the copy because the cdhash has to be that of the file executed.
#
# The setup reads nothing from stdin, which is left for the probe: ssh forwards it to whichever
# remote command runs first, and that used to be this one.
COPY="cp $STAGE/$NAME $REMOTE_BIN/$NAME &&"
[ "$STAGE" = "$REMOTE_BIN" ] && COPY=
ssh_sudo "$COPY chmod 755 $REMOTE_BIN/$NAME &&
	$SIGN $REMOTE_BIN/$NAME &&
	for h in \$(ldid -h $REMOTE_BIN/$NAME | sed -n 's/^CDHash=//p'); do
		jbctl trustcache add \$h >/dev/null 2>&1
	done" </dev/null >/dev/null

PREFIX=
if [ "${OSLIFT_PROBE_ENV:-}" = pack ]; then
	PREFIX="DYLD_LIBRARY_PATH=/var/jb/usr/lib/oslift/lib DYLD_FRAMEWORK_PATH=/var/jb/usr/lib/oslift/Frameworks"
elif [ -n "${OSLIFT_PROBE_ENV:-}" ]; then
	PREFIX=$OSLIFT_PROBE_ENV
fi

ssh_run "$PREFIX $REMOTE_BIN/$NAME $*"
