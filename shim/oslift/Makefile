# The stand-ins the package ships, for libraries 17.0 has no file for and the device cannot write
# itself. Not per-app: the inputs are the two OS versions. The symbol-level gap is liboslift.dylib,
# which tools/mkshim.py builds into build/oslift.
#
# These need no dyld hook. They are absent from the shared cache, so dyld falls through to
# DYLD_LIBRARY_PATH (lib/) and DYLD_FRAMEWORK_PATH (Frameworks/) and our file becomes the
# library.
#
# -enable-library-evolution is required for the Swift pieces: dispatch thunks (Tj) are only
# emitted for class members under library evolution, which is how OS frameworks are built,
# and the app imports those thunks by name.

SDK    := $(shell xcrun -sdk iphoneos --show-sdk-path)
# The oldest OS these load on, which decides which runtime entry points swiftc calls. Built for
# 17.0, libswiftSynchronization calls swift_getTypeByMangledNameInContext2, which 16.5 and 15.0
# lack, strongly -- and the pack re-exports it, so mklayer's plain dlopen of the pack would fail on
# both and no layer be written. Built for 15.0 it calls the older form every supported OS has, with
# the same 19 exports. No compatibility library, as mkshim builds the pack: swiftc would link
# libswiftCompatibility56 for 15.0, which needs a libc++ this link does not have, to patch a
# concurrency runtime neither of these Swift files uses.
IOS    := 15.0
SWIFT_RUNTIME := -runtime-compatibility-version none
# One slice: every process that loads these is arm64 -- the lifted app, and mklayer, which is
# built arm64 for that reason (tweaks/OSLift/Makefile).
ARCHS  := arm64
OUT    := build
CLANG  := xcrun -sdk iphoneos clang
SWIFTC := xcrun -sdk iphoneos swiftc

# What the package ships from here. Anything else under lib/ is left from an older build and is
# pruned, because mkshim re-exports, and the package stages, whatever lib/ holds.
LIBS := $(OUT)/lib/libswiftSynchronization.dylib $(OUT)/lib/libswiftObservation.dylib
STALE := $(filter-out $(LIBS),$(wildcard $(OUT)/lib/*.dylib))

.PHONY: all clean prune
all: prune $(LIBS) $(OUT)/Frameworks/ImagePlayground.framework/ImagePlayground $(OUT)/previous.txt

$(OUT) $(OUT)/lib $(OUT)/Frameworks/ImagePlayground.framework:
	mkdir -p $@

prune:
	$(if $(STALE),rm -f $(STALE))

# The libraries an OS lacks whose contents a library it has held before: the eight iOS 18 splits
# of libswiftDarwin (libswift_errno, libswift_math, ...), the libswift_DarwinFoundation1-3 that
# hold theirs since iOS 26, and a few more. The device writes a shell for each one it lacks, an
# empty dylib whose one load command of note is LC_REEXPORT_DYLIB of the older library
# (mkstubdylib --reexport), and this table is what tells it which library that is, read from the
# SDK's own `$ld$previous` directives rather than listed by hand. Per SDK, so rebuilt when the SDK
# changes.
$(OUT)/previous.txt: ../../tools/ldprevious.py $(SDK)/SDKSettings.json Makefile | $(OUT)
	python3 ../../tools/ldprevious.py --sdk "$(SDK)" --out $@

# The per-arch builds of $(1) into $(2), and gone after. One slice is moved rather than wrapped:
# lipo gives even one a fat header, padded to 16 KB.
merge = $(if $(word 2,$(1)),lipo -create $(1) -output $(2) && rm -f $(1),mv $(1) $(2))

# The features are the layout: @_rawLayout is what gives a cell the size and alignment of what it
# wraps, Builtin is how the raw layout's address is taken, and @_staticExclusiveOnly comes with
# both. Without them the types would still compile, to the wrong size -- see Synchronization.swift.
SYNC_FEATURES := RawLayout BuiltinModule StaticExclusiveOnly

# swiftc builds one slice at a time, so these are built per arch and merged. Both depend on this
# file as well, since a flag changed here -- the deployment target, above -- changes what they
# import.
$(OUT)/lib/libswiftSynchronization.dylib: Synchronization.swift Makefile | $(OUT)/lib
	for a in $(ARCHS); do \
		$(SWIFTC) -target $$a-apple-ios$(IOS) $(SWIFT_RUNTIME) -module-name Synchronization \
			-enable-library-evolution -emit-library -o $(OUT)/sync.$$a.dylib $< \
			$(foreach f,$(SYNC_FEATURES),-enable-experimental-feature $(f)) \
			-Xlinker -install_name -Xlinker /usr/lib/swift/libswiftSynchronization.dylib \
			-Xlinker -ignore_auto_link -L "$(SDK)/usr/lib/swift" \
			-lswiftCore -lswiftDarwin || exit 1; \
	done
	$(call merge,$(foreach a,$(ARCHS),$(OUT)/sync.$(a).dylib),$@)
	ldid -S $@

# Observation, which 16.5 and 15.x have no library for (17.0 does, so there dyld finds the OS's
# own file in the shared cache first and this one is never loaded). It is the one library an OS
# merely lacks that cannot be left to an empty stand-in and the layer: every @Observable class's
# conformance names its protocol descriptor and every property access goes through its registrar,
# so it has to be real (Observation.swift says why, and what 16.5 did without it). No experimental
# features; -lobjc because its classes are Swift classes on an Objective-C platform.
$(OUT)/lib/libswiftObservation.dylib: Observation.swift Makefile | $(OUT)/lib
	for a in $(ARCHS); do \
		$(SWIFTC) -target $$a-apple-ios$(IOS) $(SWIFT_RUNTIME) -module-name Observation \
			-enable-library-evolution -emit-library -O -o $(OUT)/obs.$$a.dylib $< \
			-Xlinker -install_name -Xlinker /usr/lib/swift/libswiftObservation.dylib \
			-Xlinker -ignore_auto_link -L "$(SDK)/usr/lib/swift" -L "$(SDK)/usr/lib" \
			-lswiftCore -lswiftDarwin -lswiftDispatch -lswiftObjectiveC -lswift_Concurrency -lobjc || exit 1; \
	done
	$(call merge,$(foreach a,$(ARCHS),$(OUT)/obs.$(a).dylib),$@)
	ldid -S $@

# Nothing here for any other library an OS merely lacks: which libraries an OS is missing is only
# knowable on that OS, so the device writes its own -- osliftgap --absent reports them and liftd
# runs mkstubdylib. An empty stand-in is all those need, since the symbols are the layer's to
# answer. This file does not grow per OS version.
#
# What stays here is only what a stand-in has to be *more* than empty for and the device cannot
# write: Synchronization and ImagePlayground need declared types of the right size, which takes a
# compiler, and Observation (above) needs behaviour. None is per-OS. A stand-in that only
# re-exports a library the OS has is written on the device from previous.txt, above.

$(OUT)/Frameworks/ImagePlayground.framework/ImagePlayground: ImagePlayground.swift Makefile \
		| $(OUT)/Frameworks/ImagePlayground.framework
	for a in $(ARCHS); do \
		$(SWIFTC) -target $$a-apple-ios$(IOS) $(SWIFT_RUNTIME) -module-name ImagePlayground \
			-enable-library-evolution -emit-library -o $(OUT)/ip.$$a.dylib $< \
			-Xlinker -install_name \
			-Xlinker /System/Library/Frameworks/ImagePlayground.framework/ImagePlayground \
			|| exit 1; \
	done
	$(call merge,$(foreach a,$(ARCHS),$(OUT)/ip.$(a).dylib),$@)
	ldid -S $@


clean:
	rm -rf $(OUT)
