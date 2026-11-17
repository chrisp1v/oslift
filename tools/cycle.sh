#!/bin/bash
# One development iteration: build the shim, install it, launch the app, wait for it to leave,
# open a document in it if it did not (tools/opendoc.py, through ios-mcp), pull its log, diagnose.
#
#   tools/cycle.sh [--no-build] [--env "VAR=1 VAR2=x"] [--no-fault-report] [--timeout 60]
#                  [--accept-coverage] [--per-app]
#
# The pack is planned from the SDK (tools/sdkmap.py's worklist, OSLIFT_WORKLIST), as it ships:
# one pack for every app, the rest written on the phone for each. --per-app plans it from one
# app's gap instead (OSLIFT_GAP), the way it was built before; measured on Goodnotes the two
# differ in four symbols, three ObjC classes the per-app pack defines empty and the SDK pack leaves
# nil, which is what every other app's availability check needs from a pack built for all of them.
#
# The device comes from the environment: OSLIFT_HOST, OSLIFT_PORT, OSLIFT_USER, OSLIFT_PASS,
# OSLIFT_UDID (which USB device to forward to; the first iPhone otherwise), OSLIFT_BUNDLE,
# OSLIFT_APP (the extracted .app, for diagnosis), OSLIFT_CACHE (a local copy of the device's
# shared cache), OSLIFT_OPENDOC_ARGS (extra arguments for tools/opendoc.py, such as another app's
# --doc and labels).
#
# OSLIFT_FAULT_REPORT is armed on every run unless --no-fault-report says otherwise: the phone's
# ReportCrash is wedged ("Corpse failure, too many"), so the in-process report is the only one a
# crash leaves, and a run without it found a SIGBUS it could not name.
set -u

HOST=${OSLIFT_HOST:-127.0.0.1}
PORT=${OSLIFT_PORT:-2222}
USER=${OSLIFT_USER:-mobile}
PASS=${OSLIFT_PASS:-alpine}
BUNDLE=${OSLIFT_BUNDLE:-com.goodnotesapp.x}
GAP=${OSLIFT_GAP:-work/gap-goodnotes.json}
WORKLIST=${OSLIFT_WORKLIST:-build/sdk/27.0/worklist.json}
PER_APP=0
APP=${OSLIFT_APP:-}
ROOT=$(cd "$(dirname "$0")/.." && pwd)
STANDINS=$ROOT/shim/oslift/build
REMOTE_LIB=/var/jb/usr/lib/oslift
LOG=/var/mobile/Library/Logs/oslift-stderr.log
LOCAL_LOG=${TMPDIR:-/tmp}/oslift-run.log

BUILD=1
TIMEOUT=60
# How long the app gets to come up before the document check starts driving it.
SETTLE=10
EXTRA_ENV=""
FAULT_REPORT="OSLIFT_FAULT_REPORT=1"
ACCEPT_COVERAGE=0
while [ $# -gt 0 ]; do
	case $1 in
	--no-build) BUILD=0 ;;
	--env) EXTRA_ENV=${2:?--env needs a value}; shift ;;
	--no-fault-report) FAULT_REPORT="" ;;
	--accept-coverage) ACCEPT_COVERAGE=1 ;;
	--per-app) PER_APP=1 ;;
	--timeout) TIMEOUT=${2:?--timeout needs a value}; shift ;;
	--settle) SETTLE=${2:?--settle needs a value}; shift ;;
	*) echo "unknown argument: $1" >&2; exit 2 ;;
	esac
	shift
done
EXTRA_ENV="$FAULT_REPORT $EXTRA_ENV"

# The USB forwards ssh and ios-mcp ride on. iproxy exits when the phone is unplugged or the Mac
# sleeps, and every later step then fails as a refused connection that names nothing. Restarted
# here as children of this run, not kept alive by a LaunchAgent. A local listener is not proof of
# a forward -- iproxy listens whether or not the phone answers -- so the process is what is checked.
forward() {
	local port=$1 remote=$2
	# Anchored to the start of the argument list: unanchored, it matched any shell whose own
	# command line mentioned the forward, including the one that ran this script.
	pgrep -f "^([^ ]*/)?iproxy .*$port:$remote" >/dev/null && return 0
	if [ -z "${UDID:-}" ]; then
		for u in $(idevice_id -l 2>/dev/null); do
			case $(ideviceinfo -u "$u" -k ProductType 2>/dev/null) in
			iPhone*) UDID=$u; break ;;
			esac
		done
	fi
	if [ -z "${UDID:-}" ]; then
		echo "no iPhone on USB to forward $port to" >&2
		return 1
	fi
	nohup iproxy -u "$UDID" "$port:$remote" >/dev/null 2>&1 &
	echo "== forwarding $port to the phone's $remote (iproxy was not running)"
	sleep 1
}

if [ "$HOST" = 127.0.0.1 ]; then
	UDID=${OSLIFT_UDID:-}
	forward "$PORT" 22 || exit 1
	forward 8090 8090 || exit 1
fi

OPTS=(-o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR)

ssh_run() {
	sshpass -p "$PASS" ssh -p "$PORT" "${OPTS[@]}" "$USER@$HOST" "$@"
}

# An empty prompt, because sudo's own ends without a newline: it ran into the first line of the
# command's output, and filtering the prompt out took that line with it -- the first library of
# every list read back this way, and the summary line of every coverage report.
ssh_sudo() {
	ssh_run "echo '$PASS' | sudo -S -p '' sh -c '$1' 2>&1"
}

copy() {
	sshpass -p "$PASS" scp -P "$PORT" "${OPTS[@]}" "$1" "$USER@$HOST:$2" >/dev/null ||
		{ echo "copy failed: $1" >&2; exit 1; }
}

fetch() {
	sshpass -p "$PASS" scp -P "$PORT" "${OPTS[@]}" "$USER@$HOST:$1" "$2" >/dev/null 2>&1
}

have_app() {
	[ -n "$APP" ] && [ -d "$APP" ]
}

if [ "$BUILD" = 1 ]; then
	echo "== building"
	# The stand-ins go first: the shim re-exports them, so they have to exist before it links.
	if ! make -s -C "$ROOT/shim/oslift" all > /tmp/oslift-standins.log 2>&1; then
		grep -iE 'error' /tmp/oslift-standins.log | head -20
		echo "stand-in build failed; see /tmp/oslift-standins.log" >&2
		exit 1
	fi
	# The methods the SDK adds, as the table the shim reads at load from beside the pack
	# (build/oslift/objc-standins.txt, installed below). No app: the table is the whole SDK's worth
	# and says nothing about any app or any OS version, so it needs no extracted bundle and does
	# not have to be regenerated for a second device. The shim installs a row only where the
	# running OS lacks the method and the app names the selector, both of which it can see for
	# itself.
	#
	# Its exit status is still checked and its stderr still kept: this used to be filtered against
	# an extracted app, where a partial extraction wrote a table a fraction of the real size and
	# discarding both turned that into a green build whose missing stand-ins only showed up as an
	# unrecognized selector on opening a document.
	if ! python3 "$ROOT/tools/selgap.py" > /tmp/oslift-selgap.log 2>&1; then
		tail -3 /tmp/oslift-selgap.log >&2
		echo "selgap failed; the method table would be incomplete" >&2
		exit 1
	fi
	tail -2 /tmp/oslift-selgap.log
	# --forwards-only is what ships: the generated layer writes every nominal type descriptor on
	# device, and two definitions of one descriptor kills the app at 2 s. Without it this loop
	# built a pack that defined them too, so a run here did not test what a .deb install does.
	if [ "$PER_APP" = 1 ]; then
		MKSHIM=("$ROOT/tools/mkshim.py" "$ROOT/$GAP" --forwards-only)
		have_app && MKSHIM+=(--app "$APP")
	elif [ -f "$ROOT/$WORKLIST" ]; then
		MKSHIM=("$ROOT/tools/mkshim.py" --sdk-plan "$ROOT/$WORKLIST" --forwards-only)
	else
		echo "no SDK worklist at $WORKLIST: run tools/sdkmap.py once, or pass --per-app" >&2
		exit 1
	fi
	if ! python3 "${MKSHIM[@]}" > /tmp/oslift-build.log 2>&1; then
		grep -iE 'error' /tmp/oslift-build.log | head -20
		echo "build failed; see /tmp/oslift-build.log" >&2
		exit 1
	fi
	grep -E 'reexport [0-9]+|error' /tmp/oslift-build.log | head -5
	# No shader step: the daemon rebuilds an app's shader libraries on the device (osliftmetal),
	# so a run here tests what a .deb install does rather than a library the Mac made.
	if have_app; then
		python3 "$ROOT/tools/foldcheck.py" --brief --app "$APP" || true
	fi
fi

echo "== installing"
copy "$ROOT/build/oslift/liboslift.dylib" /var/mobile/liboslift.dylib
# No trustcache add. These are dylibs, and a dylib under /var/jb loads on its adhoc signature
# alone -- measured by launching the app on a layer whose cdhash was provably absent from the
# trustcache. What does need an entry is a spawned executable, which is why tools/runprobe.sh
# still adds one for each probe it installs.
ssh_sudo "cp /var/mobile/liboslift.dylib $REMOTE_LIB/liboslift.dylib.new &&
	mv $REMOTE_LIB/liboslift.dylib.new $REMOTE_LIB/liboslift.dylib"
# The method stand-ins are data beside the pack, not part of it: without this the loop would test
# a pack against whatever table the last package left there, or none.
copy "$ROOT/build/oslift/objc-standins.txt" /var/mobile/objc-standins.txt
ssh_sudo "cp /var/mobile/objc-standins.txt $REMOTE_LIB/objc-standins.txt.new &&
	mv $REMOTE_LIB/objc-standins.txt.new $REMOTE_LIB/objc-standins.txt"

for lib in "$STANDINS"/lib/*.dylib; do
	[ -f "$lib" ] || continue
	name=$(basename "$lib")
	copy "$lib" "/var/mobile/$name"
	ssh_sudo "cp /var/mobile/$name $REMOTE_LIB/lib/$name.new &&
		mv $REMOTE_LIB/lib/$name.new $REMOTE_LIB/lib/$name"
done

# The framework stand-ins, reached through DYLD_FRAMEWORK_PATH. Only `make package` used to stage
# these, so a rebuilt one silently never reached the device from this loop.
for fw in "$STANDINS"/Frameworks/*.framework; do
	name=$(basename "$fw" .framework)
	[ -f "$fw/$name" ] || continue
	copy "$fw/$name" "/var/mobile/$name"
	ssh_sudo "mkdir -p $REMOTE_LIB/Frameworks/$name.framework &&
		cp /var/mobile/$name $REMOTE_LIB/Frameworks/$name.framework/$name.new &&
		mv $REMOTE_LIB/Frameworks/$name.framework/$name.new \
			$REMOTE_LIB/Frameworks/$name.framework/$name"
done

# Written every run, empty when none was asked for: the file persists on the device, so last
# run's variables would quietly change the meaning of this one. Said out loud rather than done
# quietly -- a diagnostic armed by hand is disarmed here, and a run that reports nothing because of
# that looks like a run that found nothing.
: > /tmp/oslift-extra-env
if [ -n "${EXTRA_ENV// /}" ]; then
	# Unquoted on purpose: the hook reads one KEY=VALUE per line.
	printf '%s\n' $EXTRA_ENV > /tmp/oslift-extra-env
else
	had=$(ssh_run "cat $REMOTE_LIB/extra-env 2>/dev/null | tr '\n' ' '")
	if [ -n "$had" ]; then
		echo "== clearing the environment this run did not ask for: $had"
	fi
fi
copy /tmp/oslift-extra-env /var/mobile/extra-env
ssh_sudo "cp /var/mobile/extra-env $REMOTE_LIB/extra-env"

echo "== launching $BUNDLE"
ssh_sudo ": > $LOG"
copy "$ROOT/tools/waitapp.sh" /var/mobile/waitapp.sh
EXE=""
have_app && EXE=$(basename "${APP%.app}")
# The watch runs beside the document check rather than before it: it used to take the whole
# timeout on its own, a minute of nothing on every run, before the screen was touched at all.
WAIT_OUT=$LOCAL_LOG.wait
ssh_run "sh /var/mobile/waitapp.sh $BUNDLE $TIMEOUT $EXE" > "$WAIT_OUT" &
WAIT_PID=$!
sleep "$SETTLE"

# The launch only proves the app comes up on its library. Opening a document is where the canvas
# and the renderers start, and a SIGBUS sat behind it for as long as this loop only watched the
# process list. It needs the screen, which ios-mcp drives; without that the step is skipped and
# says so, rather than passing, and the watch runs out its timeout as it did before.
DOC_FAILED=0
if kill -0 "$WAIT_PID" 2>/dev/null; then
	# Unquoted on purpose: one word per argument.
	python3 "$ROOT/tools/opendoc.py" "$BUNDLE" --shot "$LOCAL_LOG.jpg" ${OSLIFT_OPENDOC_ARGS:-}
	case $? in
	0) ssh_run "touch /var/mobile/waitapp.stop" ;;
	2) echo "== document open SKIPPED: the device could not be driven" ;;
	*) DOC_FAILED=1; ssh_run "touch /var/mobile/waitapp.stop" ;;
	esac
fi
wait "$WAIT_PID"
ELAPSED=$(cat "$WAIT_OUT")

# Truncated on a failed fetch rather than left alone, so the diagnosis below cannot be of the
# previous run's log.
fetch "$LOG" "$LOCAL_LOG" || { echo "could not fetch $LOG" >&2; : > "$LOCAL_LOG"; }

case $ELAPSED in
alive) echo "== still running at the end of the run" ;;
"never started") echo "== never started" ;;
*) echo "== exited after ${ELAPSED}s" ;;
esac
echo "   log: $LOCAL_LOG"
echo

# Unconditional: diagnose.py used to need an extracted .app, so a run without one skipped
# diagnosis altogether and a crash in the log went unreported. Its status is the run's status.
CRASHED=0
if have_app; then
	python3 "$ROOT/tools/diagnose.py" "$LOCAL_LOG" --app "$APP" || CRASHED=1
	CACHE=${OSLIFT_CACHE:-$ROOT/work/dsc-17.0/dyld_shared_cache_arm64e}
	if [ -f "$CACHE" ] && grep -aq 'fatal signal' "$LOCAL_LOG"; then
		echo
		if python3 "$ROOT/tools/symbolicate.py" "$LOCAL_LOG" --cache "$CACHE" \
			> "$LOCAL_LOG.named" 2>/dev/null; then
			echo "   symbolicated: $LOCAL_LOG.named"
		else
			echo "   symbolicate.py failed; the report above is still the addresses" >&2
		fi
	fi
else
	echo "set OSLIFT_APP to the extracted .app for frame-level diagnosis" >&2
	python3 "$ROOT/tools/diagnose.py" "$LOCAL_LOG" || CRASHED=1
fi

# Whether this build would also run on the other OSes this project supports. Both of these are
# static and take a second, and both have caught a real defect that a 17.0 run cannot see -- a
# strongly referenced library absent from 16.5, which is an app that does not launch at all, and
# on 15.0 a pack that bound six symbols where only 16.5 has them, which no lifted app survives.
# Run here because a check nobody runs rots, and these were written off the back of a 16.5
# investigation that nothing would have repeated.
#
# Advisory: a 17.0 run is not failed by a 16.5 or 15.0 finding, since that is not what it was
# testing. Named rather than globbed: baseline/ holds older partial exports of the same OS, and a
# check that silently includes one of those is answering a different question. Each is used when
# its file is there, since the baselines are built locally and not every checkout has all three.
BASELINES=()
for b in "$ROOT"/baseline/ios-17.0-full.json.gz "$ROOT"/baseline/ios-16.5.json.gz \
	"$ROOT"/baseline/ios-15.0.json.gz; do
	[ -f "$b" ] && BASELINES+=("$b")
done
for b in ${BASELINES[@]+"${BASELINES[@]}"}; do
	python3 "$ROOT/tools/packcheck.py" "$ROOT/build/oslift/liboslift.dylib" "$b" 2>&1 | tail -1
	# The stand-ins the pack re-exports load with it, in mklayer's plain dlopen too, so an import
	# one of them cannot bind fails the pack as surely as one of its own: libswiftSynchronization's
	# did on 16.5 and 15.0 while the pack's own check passed. Said only when one fails.
	for s in "$STANDINS"/lib/*.dylib "$STANDINS"/Frameworks/*.framework; do
		case "$s" in *.framework) s=$s/$(basename "$s" .framework) ;; esac
		[ -f "$s" ] || continue
		out=$(python3 "$ROOT/tools/packcheck.py" "$s" "$b" --quiet 2>&1) ||
			printf '   stand-in %s: %s\n' "${s##*/}" "$(printf '%s\n' "$out" | tail -1)"
	done
done
# The library list the device wrote for this app, which is what makes the question concrete
# rather than a guess at what it imports.
DEVLIBS=$(ssh_sudo "cat /var/jb/var/cache/oslift/$BUNDLE/*/libs.txt 2>/dev/null" | head -400)
if [ -n "$DEVLIBS" ] && [ ${#BASELINES[@]} -gt 0 ]; then
	printf '%s\n' "$DEVLIBS" > /tmp/oslift-libs.txt
	# 15.0's dyld comes with its extracted cache, so the hook's two symbols are checked there
	# too; 17.0's is the device's own, which liftd reads at startup.
	DYLDS=()
	[ -f "$ROOT/work/dsc-15.0/dyld" ] && DYLDS=(--dyld "$ROOT/work/dsc-15.0/dyld")
	python3 "$ROOT/tools/oscheck.py" "${BASELINES[@]}" ${DYLDS[@]+"${DYLDS[@]}"} \
		--aliases "$ROOT/shim/ondevice/reexports.txt" --previous "$STANDINS/previous.txt" \
		--libs /tmp/oslift-libs.txt --quiet ||
		echo "   (advisory: see tools/oscheck.py -- this run was on 17.0)" >&2
fi

# What became of the app's gap, against the report accepted for this app on this OS. A generator,
# pack or shim change that turns an answer back into a stub fails the run here, where a launch
# that happens not to reach that symbol would pass. --accept-coverage records this run's report as
# the new baseline, which is how an intended change is taken.
echo
echo "== coverage"
COVERAGE_FAILED=0
OSVER=$(ssh_run "plutil -key ProductVersion /System/Library/CoreServices/SystemVersion.plist")
ACCEPTED=$ROOT/reports/$BUNDLE-$OSVER.coverage.json
NEWCOV=/tmp/oslift-coverage.json
ssh_sudo "cat /var/jb/var/cache/oslift/$BUNDLE/*/coverage.json 2>/dev/null" > "$NEWCOV"
if [ ! -s "$NEWCOV" ]; then
	echo "   the device wrote no coverage report for $BUNDLE"
	COVERAGE_FAILED=1
elif [ "$ACCEPT_COVERAGE" = 1 ]; then
	mkdir -p "$ROOT/reports"
	cp "$NEWCOV" "$ACCEPTED"
	python3 "$ROOT/tools/coverage.py" show "$ACCEPTED"
	echo "   accepted as ${ACCEPTED#"$ROOT"/}"
elif [ -f "$ACCEPTED" ]; then
	python3 "$ROOT/tools/coverage.py" diff "$ACCEPTED" "$NEWCOV" || COVERAGE_FAILED=1
else
	python3 "$ROOT/tools/coverage.py" show "$NEWCOV"
	echo "   nothing accepted for $BUNDLE on $OSVER yet; --accept-coverage records this one"
fi

# A run whose app raised has not passed, whatever it printed above and however long the process
# happened to be in the list when it was sampled.
[ "$DOC_FAILED" = 1 ] && CRASHED=1
if [ "$CRASHED" = 1 ]; then
	echo
	echo "== FAILED: the app did not survive this run" >&2
	exit 1
fi
if [ "$COVERAGE_FAILED" = 1 ]; then
	echo
	echo "== FAILED: the gap's coverage is worse than the accepted report" >&2
	exit 1
fi
