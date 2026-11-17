# The deployment target is the package's floor, `firmware (>= 15.0)` in control, and the two must
# move together. 15.0 is as low as the evidence goes: every private class and selector the tweaks
# hook or send to was class-dumped from the 15.0 (19A346), 16.5 (20F66) and 17.0 (21A329) caches
# and is present in all three (PrivateAPI.h), and RunningBoard reads executionOptions' bits the
# same way in all three. Running on 15.x is not verified on a device. 16.5 is the newest SDK theos
# has here; nothing calls a public API newer than 15.0.
TARGET := iphone:clang:16.5:15.0
ARCHS = arm64 arm64e
THEOS_PACKAGE_SCHEME = rootless
INSTALL_TARGET_PROCESSES = appstored installd Preferences

# A build of the same sources is the same bytes. Logos walks Perl hashes as it writes, so with
# Perl's per-run seed the same .x comes out in a different order from one run to the next; and ld
# puts each object's modification time in the debug map, which the UUID is computed over, so even
# identical code linked twice differs. ZERO_AR_DATE has ld write zero there instead.
export PERL_HASH_SEED = 0
export ZERO_AR_DATE = 1

include theos-tools.mk
include $(THEOS)/makefiles/common.mk

# The Settings pane. A subproject inherits the TARGET above through the environment theos exports.
SUBPROJECTS += settings

TWEAK_NAME = OSLift OSLiftEnv
# OSLiftPrefs.c is the one preferences reader, compiled into each process that reads them.
OSLift_FILES = Tweak.x OSLiftPrefs.c
OSLift_CFLAGS = -fobjc-arc -I../../dyldhook

# Where the layer lives, not how it is built: oslift_build.c spawns and locks, and is the daemon's.
OSLiftEnv_FILES = envhook.x OSLiftPrefs.c ../../dyldhook/oslift_needslift.c \
                  ../../dyldhook/oslift_layer.c
OSLiftEnv_CFLAGS = -fobjc-arc -I../../dyldhook
OSLiftEnv_FRAMEWORKS = CoreFoundation

TOOL_NAME = oslift_liftd osliftgap mklayer mkstubdylib osliftfamily osliftmetal

# The entitlements are not optional: the daemon needs task_for_pid and the right to write
# another process's text.
oslift_liftd_FILES = ../../dyldhook/oslift_liftd.c ../../dyldhook/oslift_hookcore.c \
                     ../../dyldhook/oslift_needslift.c ../../dyldhook/oslift_layer.c \
                     ../../dyldhook/oslift_build.c ../../dyldhook/oslift_gate.c
oslift_liftd_CFLAGS = -I../../dyldhook -fno-objc-arc
oslift_liftd_FRAMEWORKS = CoreFoundation
oslift_liftd_CODESIGN_FLAGS = -Soslift_liftd.entitlements
oslift_liftd_INSTALL_PATH = /usr/libexec

# The generators the daemon spawns. Separate executables on purpose: osliftgap dlopens every OS
# framework the bundle imports, and that has to die with the process rather than stay resident in
# a root daemon. They must also live somewhere the jailbreak trusts -- the same binary under
# /var/mobile is SIGKILLed.
osliftgap_FILES = ../../shim/ondevice/osliftgap.c ../../dyldhook/oslift_needslift.c
osliftgap_CFLAGS = -fno-objc-arc -O2 -I../../dyldhook
osliftgap_FRAMEWORKS = CoreFoundation
osliftgap_INSTALL_PATH = /usr/libexec/oslift

# codesign.c writes the layer's CodeDirectory, so no ldid is spawned to sign it. mklayer_*.c are
# its record units, its layout and its Mach-O writer (mklayer.h says which is which), taken by
# wildcard so a new unit is built without an edit here. exporttrie.c reads the OS libraries'
# exports, where the donor unit looks for opaque type descriptors.
#
# -O2 on the generators because theos builds a debug package unoptimised and a release one for
# size, and each of them runs with an app suspended waiting for it.
mklayer_FILES = $(sort $(wildcard ../../shim/ondevice/mklayer*.c)) \
	../../shim/ondevice/codesign.c ../../shim/ondevice/abirewrite.c \
	../../shim/ondevice/exporttrie.c
mklayer_CFLAGS = -fno-objc-arc -O2 -I../../shim/ondevice
# zlib, for sdk-conformances.txt.gz: in the shared cache of every OS the package supports.
mklayer_LIBRARIES = z
mklayer_INSTALL_PATH = /usr/libexec/oslift
# arm64 alone, because mklayer dlopens the pack and the stand-ins, and a process loads only its own
# slice: built fat, it ran arm64e on this A13, so the pack and every stand-in needed an arm64e
# slice for it alone -- 1.17 MB of the pack's 2.3. arm64 is what the app it writes the layer for
# runs as, too. The other tools load none of them.
mklayer_ARCHS = arm64

# A library this OS has no file for, written on the device because which ones are missing is only
# knowable on the OS that is missing them: the package cannot ship a stand-in for a library it
# does not know will be absent.
mkstubdylib_FILES = ../../shim/ondevice/mkstubdylib.c ../../shim/ondevice/codesign.c
mkstubdylib_CFLAGS = -fno-objc-arc -O2 -I../../shim/ondevice
mkstubdylib_INSTALL_PATH = /usr/libexec/oslift

# The SDK's reviewed rename families applied to an app's gap: which imports this OS exports under a
# family's older names, as an alias table for mklayer. Its own process for osliftgap's reason -- it
# opens the libraries the gap is imported from. arm64 alone, like mklayer, which runs beside it with
# the same libraries open: nothing here needs arm64e, and arm64 is enough for now.
osliftfamily_FILES = ../../shim/ondevice/osliftfamily.c ../../shim/ondevice/exporttrie.c
osliftfamily_CFLAGS = -fno-objc-arc -O2 -I../../shim/ondevice
osliftfamily_INSTALL_PATH = /usr/libexec/oslift
osliftfamily_ARCHS = arm64

# Rebuilds an app's shader libraries for this OS, and fetches the Metal toolchain that does the
# rebuilding where the device has none. A tool of its own like the generators: it runs Apple's
# toolchain and holds an 88 MB executable mapped while it signs it, none of which belongs in the
# daemon. ARC for the one Objective-C file, the download.
osliftmetal_FILES = ../../shim/ondevice/osliftmetal.c ../../shim/ondevice/metallib.c \
                    ../../shim/ondevice/metaltoolchain.c ../../shim/ondevice/apfsimage.c \
                    ../../shim/ondevice/machofile.c ../../shim/ondevice/codesign.c \
                    ../../shim/ondevice/metaldownload.m
osliftmetal_CFLAGS = -fobjc-arc -O2 -I../../shim -I../../shim/ondevice -I../../dyldhook
osliftmetal_FRAMEWORKS = Foundation CoreFoundation
osliftmetal_LIBRARIES = AppleArchive z compression
osliftmetal_INSTALL_PATH = /usr/libexec/oslift

include $(THEOS_MAKE_PATH)/tweak.mk
include $(THEOS_MAKE_PATH)/tool.mk
include $(THEOS_MAKE_PATH)/aggregate.mk

SHIM_DIR = $(THEOS_PROJECT_DIR)/../../build/oslift
# The stand-in libraries for dylibs absent from this OS's shared cache, and previous.txt. They are
# built by shim/oslift, not by mkshim, so they are not under SHIM_DIR.
STANDIN_DIR = $(THEOS_PROJECT_DIR)/../../shim/oslift/build
OSLIFT_LIB = /usr/lib/oslift
STAGE = $(THEOS_STAGING_DIR)$(OSLIFT_LIB)
DAEMON_STAGE = $(THEOS_STAGING_DIR)/Library/LaunchDaemons

# Everything staged here is a property of the (device OS, app OS) pair, never of an app, and
# all of it sits under our own prefix: nothing is written into Dopamine's basebin or fakelib.
# Only libraries absent from the shared cache belong here, since that is the only case
# DYLD_LIBRARY_PATH resolves.
before-package::
	mkdir -p $(DAEMON_STAGE)
	cp $(THEOS_PROJECT_DIR)/com.oslift.liftd.plist $(DAEMON_STAGE)/
	mkdir -p $(STAGE)
	cp $(THEOS_PROJECT_DIR)/../../shim/ondevice/reexports.txt \
		$(THEOS_PROJECT_DIR)/../../shim/ondevice/renames.txt \
		$(THEOS_PROJECT_DIR)/../../shim/ondevice/equivalents.txt $(STAGE)/
	@if [ -f $(SHIM_DIR)/liboslift.dylib ]; then \
		mkdir -p $(STAGE)/lib $(STAGE)/Frameworks; \
		cp $(SHIM_DIR)/liboslift.dylib $(SHIM_DIR)/opaque-self.txt $(SHIM_DIR)/objc-standins.txt \
			$(SHIM_DIR)/generic-requirements.txt $(SHIM_DIR)/pack-overrides.txt \
			$(SHIM_DIR)/frozen-layouts.txt $(SHIM_DIR)/frozen-types.txt \
			$(SHIM_DIR)/enum-tags.txt \
			$(SHIM_DIR)/opaque-protocols.txt \
			$(SHIM_DIR)/c-variables.txt $(SHIM_DIR)/sdk-conformances.txt.gz $(STAGE)/; \
		if [ -f $(SHIM_DIR)/rename-families.txt ]; then \
			cp $(SHIM_DIR)/rename-families.txt $(STAGE)/; \
		else \
			echo "no rename families for this pack's SDK: none are staged"; \
		fi; \
		cp $(STANDIN_DIR)/previous.txt $(STAGE)/; \
		cp -R $(STANDIN_DIR)/lib/. $(STAGE)/lib/; \
		cp -R $(STANDIN_DIR)/Frameworks/. $(STAGE)/Frameworks/; \
		echo "staged shim from $(SHIM_DIR), stand-ins from $(STANDIN_DIR)"; \
	else \
		echo "WARNING: no shim at $(SHIM_DIR) -- run 'make' in shim/oslift first"; \
	fi
