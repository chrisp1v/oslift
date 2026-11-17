#!/bin/bash
# Can injection alone close the gap, with no binary rewriting? Runs on macOS; the answers are
# the premise the whole project is built on, so this exists to be re-run on a new OS pair.
#
# A: a dylib this OS has no file for. dyld adds inserted dylibs to state.loaded BEFORE it walks
#    loadDependents, and getLoader() matches an already-loaded image by install name, so an
#    inserted dylib whose install name IS the missing path can satisfy the dependency. This is
#    what shim/oslift/ relies on, via DYLD_LIBRARY_PATH rather than insertion.
#
# B: a dylib that exists but lacks a symbol. Two-level namespace binds by library ordinal, so an
#    inserted definition should NOT be consulted. Whether DYLD_FORCE_FLAT_NAMESPACE changes that
#    is the question that decides between injection and patching dyld itself.
#
# C: can a shim's initializer repair a zero data stub? Initializers cannot rescue a failed bind,
#    but they run before the app's main, and the app's imports are bound to the stub's address.
set -u
SDK=$(xcrun --show-sdk-path)
A=arm64
W=$(mktemp -d "${TMPDIR:-/tmp}/dyldprobe.XXXXXX")
trap 'rm -rf "$W"' EXIT
cd "$W"

# Runs one case and reports its real exit status: piping straight into head would report head's.
report() {
	local out st
	out=$("$@" 2>&1); st=$?
	printf '%s\n' "$out" | head -4
	echo "   exit=$st"
}

tbd() { # tbd <install-name> <symbols...>
	local name=$1; shift
	local syms; syms=$(printf '%s, ' "$@"); syms=${syms%, }
	printf -- "--- !tapi-tbd\ntbd-version:     4\ntargets:         [ %s-macos ]\n" "$A"
	printf "install-name:    '%s'\nexports:\n  - targets:     [ %s-macos ]\n" "$name" "$A"
	printf "    symbols:     [ %s ]\n...\n" "$syms"
}

# ---------- A: a dylib with no file on this OS ----------
tbd /System/Library/Frameworks/Bogus.framework/Bogus _bogus_symbol > bogus.tbd
echo 'int bogus_symbol(void) { return 4242; }' > bogus_impl.c
cat > ta.c <<'EOF'
#include <stdio.h>
extern int bogus_symbol(void);
int main(void) { printf("bogus_symbol -> %d\n", bogus_symbol()); return 0; }
EOF
# The inserted dylib's install name IS the path dyld will be looking for.
clang -dynamiclib -arch $A -isysroot "$SDK" -o libbogus_inject.dylib bogus_impl.c \
	-install_name /System/Library/Frameworks/Bogus.framework/Bogus
clang -arch $A -isysroot "$SDK" -o ta ta.c bogus.tbd

echo "=== A1: no injection (expect: Library not loaded) ==="
report ./ta
echo "=== A2: inserted dylib whose install name is the missing path ==="
report env DYLD_INSERT_LIBRARIES=$PWD/libbogus_inject.dylib ./ta

# ---------- B: a dylib that exists, missing one symbol ----------
# Its real install name, so dyld loads the real library and case B is not secretly case A.
CG=/System/Library/Frameworks/CoreGraphics.framework/CoreGraphics
CG_NAME=$(otool -D "$CG" 2>/dev/null | tail -1)
[ -n "$CG_NAME" ] || CG_NAME=$CG
tbd "$CG_NAME" _CGRectIsNull _oslift_future_symbol > fake_cg.tbd
cat > test.c <<'EOF'
#include <stdio.h>
#include <CoreGraphics/CoreGraphics.h>
extern int oslift_future_symbol(void);
int main(void) {
	printf("real CG symbol  -> %d\n", CGRectIsNull(CGRectNull));
	printf("missing symbol  -> %d\n", oslift_future_symbol());
	return 0;
}
EOF
echo 'int oslift_future_symbol(void) { return 1818; }' > future.c
clang -dynamiclib -arch $A -isysroot "$SDK" -o libfuture_inject.dylib future.c \
	-install_name "$PWD/libfuture_inject.dylib"
clang -arch $A -isysroot "$SDK" -o tb test.c fake_cg.tbd -framework CoreGraphics

echo
echo "=== B1: inject a dylib defining the missing symbol, two-level namespace ==="
report env DYLD_INSERT_LIBRARIES=$PWD/libfuture_inject.dylib ./tb
echo "=== B2: same, but DYLD_FORCE_FLAT_NAMESPACE=1 ==="
report env DYLD_FORCE_FLAT_NAMESPACE=1 DYLD_INSERT_LIBRARIES=$PWD/libfuture_inject.dylib ./tb

# ---------- C: an initializer against a zero data stub ----------
cat > repair.c <<'EOF'
#include <stdio.h>
long fake_metadata = 0;
__attribute__((constructor))
static void repair(void) {
	fake_metadata = 0xCAFE;
	printf("[shim ctor] repaired fake_metadata -> 0x%lX\n", fake_metadata);
}
EOF
cat > tr.c <<'EOF'
#include <stdio.h>
extern long fake_metadata;
int main(void) {
	printf("[app main]  sees 0x%lX -> %s\n", fake_metadata,
	       fake_metadata == 0xCAFE ? "REPAIRED before main" : "still zero");
	return fake_metadata != 0xCAFE;
}
EOF
clang -dynamiclib -arch $A -isysroot "$SDK" -o librepair.dylib repair.c \
	-install_name "$PWD/librepair.dylib"
clang -arch $A -isysroot "$SDK" -o tr tr.c librepair.dylib

echo
echo "=== C: shim initializer vs the app's main ==="
report ./tr
echo "   (0 = a constructor can repair stubs before the app runs)"
