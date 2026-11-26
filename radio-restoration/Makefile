# Build the AppKit/SwiftUI installer and its Fortran playlist selector.

SDK ?= $(shell xcrun --sdk macosx --show-sdk-path)
MIN_MACOS := 13.0
ARCH ?= $(shell uname -m)
BUILD ?= build
APP := $(BUILD)/Radio Restoration.app
CONTENTS := $(APP)/Contents
SWIFT_SOURCES := $(wildcard Sources/*.swift)
CHECK_SOURCES := $(filter-out Sources/RadioRestorationApp.swift Sources/InstallerView.swift,$(SWIFT_SOURCES))
FC = gfortran
FFLAGS ?= -O2
SWIFT_OPT ?= -O
FORTRAN_CHECKS := -std=f95 -pedantic-errors -Wall -Wextra -Werror
SWIFT_FLAGS := -sdk "$(SDK)" -target $(ARCH)-apple-macosx$(MIN_MACOS) \
	-swift-version 6 -warnings-as-errors \
	-import-objc-header Fortran/RadioArchives.h $(SWIFT_OPT)

.PHONY: app format check lint

app: $(BUILD)/RadioRestoration
	mkdir -p "$(CONTENTS)/MacOS" "$(CONTENTS)/Resources"
	cp Resources/Info.plist "$(CONTENTS)/Info.plist"
	cp Resources/Catalog.json "$(CONTENTS)/Resources/"
	cp "$<" "$(CONTENTS)/MacOS/RadioRestoration"
	codesign --force --sign - "$(APP)"
	codesign --verify --strict "$(APP)"

$(BUILD)/RadioRestoration: $(SWIFT_SOURCES) Fortran/RadioArchives.h \
		$(BUILD)/radio_archives.o Makefile
	xcrun swiftc $(SWIFT_FLAGS) $(SWIFT_SOURCES) \
		"$(BUILD)/radio_archives.o" -o "$@"

$(BUILD)/radio_archives.o: Fortran/radio_archives.f90 Makefile
	mkdir -p "$(BUILD)"
	SDKROOT="$(SDK)" MACOSX_DEPLOYMENT_TARGET="$(MIN_MACOS)" \
		"$(FC)" -arch $(ARCH) $(FORTRAN_CHECKS) $(FFLAGS) -c "$<" -o "$@"

$(BUILD)/checks: $(CHECK_SOURCES) Checks/Integration.swift \
		Fortran/RadioArchives.h $(BUILD)/radio_archives.o Makefile
	xcrun swiftc $(SWIFT_FLAGS) $(CHECK_SOURCES) Checks/Integration.swift \
		"$(BUILD)/radio_archives.o" -o "$@"

check: $(BUILD)/checks
	"$(BUILD)/checks" "$(PAYLOAD)" "$(GAME)" "$(FUSIONFIX)"

format:
	xcrun swift-format format -i --configuration .swift-format Sources/*.swift Checks/*.swift

lint:
	xcrun swift-format lint --strict --configuration .swift-format Sources/*.swift Checks/*.swift
	awk 'length > 79 { print FILENAME ":" FNR ": line exceeds 79 characters"; failure=1 } END { exit failure }' Sources/*.swift Checks/*.swift Fortran/*.f90 Fortran/*.h
