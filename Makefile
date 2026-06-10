CC ?= cc
CFLAGS ?= -Wall -Wextra -Werror -std=c11
LIBUSB_CFLAGS := $(shell pkg-config --cflags libusb-1.0)
LIBUSB_LIBS := $(shell pkg-config --libs libusb-1.0)

.PHONY: all test clean bridge app sign-bridge dext sign-dext sign-dext-release package-release hid-rumble-test

all: usb_probe

usb_probe: usb_probe.c
	$(CC) $(LIBUSB_CFLAGS) $(CFLAGS) -o $@ $< $(LIBUSB_LIBS)

test:
	sh tests/run_probe_self_test.sh
	sh tests/run_core_tests.sh
	sh tests/run_dext_config_tests.sh

clean:
	rm -rf usb_probe dist build

bridge:
	swift build

app:
	sh scripts/build_app.sh

sign-bridge:
	sh scripts/sign_bridge.sh

dext:
	sh scripts/build_dext.sh

sign-dext:
	sh scripts/sign_dext.sh

sign-dext-release:
	RECON_SIGN_MODE=developer-id sh scripts/sign_dext.sh

package-release:
	sh scripts/package_release.sh

hid-rumble-test:
	$(CC) $(CFLAGS) -o /tmp/recon_hid_rumble_test tools/recon_hid_rumble_test.c -framework CoreFoundation -framework IOKit
	/tmp/recon_hid_rumble_test
