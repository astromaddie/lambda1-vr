# Read LOCAL_SRC_FILES without invoking an Android toolchain.
my-dir = $(CURDIR)
CLEAR_VARS := /dev/null
BUILD_SHARED_LIBRARY := /dev/null
XASH3D_CONFIG := /dev/null
L1VR_STEAM_FRAME := 1
include $(mk)
sources:
	@echo $(LOCAL_SRC_FILES)
