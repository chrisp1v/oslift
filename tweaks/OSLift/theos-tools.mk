# Theos looks up each of its tools with xcrun, and asks swiftc for its version, in every make it
# starts: one per target, architecture and step, some 35 for a package. Under Apple's make 3.81,
# where Theos leaves its own cache off, it asks again at every use of a tool. That was 1.4 s of
# each make's 2 s and most of a package's minute. Asked once here, by the first make, and handed
# to the rest through the environment; included ahead of common.mk by every Makefile of the
# package. Nothing here is Swift: swiftc's version is asked only because it is on the path, and it
# is kept as Theos itself reads it.
ifeq ($(OSLIFT_THEOS_TOOLS),)
export OSLIFT_THEOS_TOOLS := 1
export TARGET_CC := $(shell xcrun -sdk iphoneos -f clang)
export TARGET_CXX := $(shell xcrun -sdk iphoneos -f clang++)
export TARGET_LD := $(TARGET_CC)
export TARGET_LIPO := $(shell xcrun -sdk iphoneos -f lipo)
export TARGET_STRIP := $(shell xcrun -sdk iphoneos -f strip)
export TARGET_CODESIGN_ALLOCATE := $(shell xcrun -sdk iphoneos -f codesign_allocate)
export TARGET_LIBTOOL := $(shell xcrun -sdk iphoneos -f libtool)
export TARGET_DSYMUTIL := $(shell xcrun -sdk iphoneos -f dsymutil)
export TARGET_SWIFTC := $(shell xcrun -sdk iphoneos -f swiftc)
export OSLIFT_SWIFT_VERSION := $(shell $(TARGET_SWIFTC) --version 2>/dev/null | head -1 | \
	cut -d'v' -f2 | cut -d' ' -f2 | cut -d'-' -f1)
endif
override _THEOS_TARGET_SWIFT_VERSION := $(OSLIFT_SWIFT_VERSION)
