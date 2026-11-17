# The Settings pane, built as a subproject of the package so it inherits TARGET and the rootless
# scheme from ../Makefile rather than restating them. PreferenceLoader finds it through
# layout/Library/PreferenceLoader/Preferences/OSLift.plist.
include ../theos-tools.mk
include $(THEOS)/makefiles/common.mk

BUNDLE_NAME = OSLiftSettings

# The preferences reader and the layer's path are the same code the tweaks and the daemon run, so
# the pane cannot disagree with them about a default or about which layer is current.
OSLiftSettings_FILES = OSLRootListController.m OSLLogController.m OSLReports.m ../OSLiftPrefs.c \
                       ../../../dyldhook/oslift_layer.c ../../../dyldhook/oslift_needslift.c
OSLiftSettings_CFLAGS = -fobjc-arc -I.. -I../../../dyldhook
OSLiftSettings_FRAMEWORKS = UIKit CoreFoundation
OSLiftSettings_PRIVATE_FRAMEWORKS = Preferences
OSLiftSettings_INSTALL_PATH = /Library/PreferenceBundles

include $(THEOS_MAKE_PATH)/bundle.mk
