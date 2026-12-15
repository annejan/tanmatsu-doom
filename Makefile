# SPDX-FileCopyrightText: 2024 Nicolai Electronics
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: CC0-1.0
#
# tanmatsu-port-kit example: the Makefile of tanmatsu-snes (8a0f99a), for the
# Tanmatsu only, with the badge targets from port-kit.mk.

# Device parameters
DEVICE ?= tanmatsu
PORT ?= /dev/ttyACM0

# Application metadata: one app per game (GAME=doom, heretic or hexen), from
# one source tree. metadata/ is Doom's, metadata-heretic/ and metadata-hexen/
# are the others'. The port kit's install-metadata and install-sd read
# metadata/ only: they are given again at the end of this file.
GAME ?= doom
METADATA_DIR_doom := metadata
METADATA_DIR_heretic := metadata-heretic
METADATA_DIR_hexen := metadata-hexen
METADATA_DIR ?= $(METADATA_DIR_$(GAME))
APP_SLUG ?= com.annejan.$(GAME)
APP_TITLE_doom := Doom
APP_TITLE_heretic := Heretic
APP_TITLE_hexen := Hexen
APP_TITLE ?= $(APP_TITLE_$(GAME))
APP_REVISION ?= 1
APP_DIR ?= /int/apps/$(APP_SLUG)

# Build parameters
# RELEASE=1: no log or console (sdkconfigs/release, which keeps the crash
# record), in a build folder of its own.
RELEASE ?= 0
ifeq ($(RELEASE), 1)
VARIANT := -release
VARIANT_SDKCONFIG := ;sdkconfigs/release
endif
IDF_VERSION ?= v6.0.2
BUILD ?= build/$(DEVICE)$(VARIANT)-$(GAME)
SDKCONFIG_DEFAULTS ?= sdkconfigs/general;sdkconfigs/$(DEVICE)$(VARIANT_SDKCONFIG)
SDKCONFIG ?= sdkconfig_$(DEVICE)$(VARIANT)-$(GAME)

# SDK: a .IDF_PATH file, then ./esp-idf, then an EIM install
IDF_PATH ?= $(shell if [ -f .IDF_PATH ]; then cat .IDF_PATH; elif [ -d "`pwd`/esp-idf" ]; then echo "`pwd`/esp-idf"; else echo '$(HOME)/.espressif/$(IDF_VERSION)/esp-idf'; fi)
IDF_TOOLS_PATH ?= $(shell if [ -f .IDF_TOOLS_PATH ]; then cat .IDF_TOOLS_PATH; elif [ -d "`pwd`/esp-idf-tools" ]; then echo "`pwd`/esp-idf-tools"; else echo '$(HOME)/.espressif/tools'; fi)
IDF_SOURCE ?= $(shell if [ -f .IDF_PATH ] || [ -d "`pwd`/esp-idf" ]; then echo '$(IDF_PATH)/export.sh'; else echo '$(HOME)/.espressif/tools/activate_idf_$(IDF_VERSION).sh'; fi)
IDF_EXPORT_QUIET ?= 1
IDF_GITHUB_ASSETS ?= dl.espressif.com/github_assets

MAKEFLAGS += --silent
SHELL := /usr/bin/env bash

ifeq ($(DEVICE), tanmatsu)
IDF_TARGET ?= esp32p4
else
$(error "This example runs on the Tanmatsu only: DEVICE=tanmatsu")
endif

IDF_PARAMS := -B $(BUILD) -DDEVICE=$(DEVICE) -DSDKCONFIG_DEFAULTS="$(SDKCONFIG_DEFAULTS)" -DSDKCONFIG=$(SDKCONFIG) -DIDF_TARGET=$(IDF_TARGET) -DGAME=$(GAME)

export IDF_PATH
export IDF_TOOLS_PATH
export IDF_GITHUB_ASSETS
export IDF_EXPORT_QUIET

.PHONY: all
all: build

.PHONY: check-sdk
check-sdk:
	@if test -d $(IDF_PATH); then \
		printf '%s\n' "ESP-IDF $(IDF_VERSION) found!"; \
	else \
		printf 'ESP-IDF SDK not found. %s\n' "Install ESP-IDF $(IDF_VERSION) and put its path in .IDF_PATH." >&2; \
		exit 1; \
	fi

.PHONY: build
build: check-sdk
	source "$(IDF_SOURCE)" >/dev/null && idf.py $(IDF_PARAMS) build

.PHONY: reconfigure
reconfigure: check-sdk
	source "$(IDF_SOURCE)" >/dev/null && idf.py $(IDF_PARAMS) reconfigure

.PHONY: menuconfig
menuconfig:
	source "$(IDF_SOURCE)" && idf.py $(IDF_PARAMS) menuconfig

.PHONY: size
size:
	source "$(IDF_SOURCE)" && idf.py $(IDF_PARAMS) size

# An existing sdkconfig_<device> wins over the fragments: delete it with the
# build folder.
.PHONY: clean
clean:
	rm -rf $(BUILD)
	rm -f sdkconfig_*

.PHONY: fullclean
fullclean: clean
	rm -rf build managed_components

include port-kit/port-kit.mk

# The port kit's two metadata rules again, with $(METADATA_DIR) for
# metadata/ (make says it overrides their recipes; that is intended).
install-metadata: tpk-check-slug
	if [ -f $(METADATA_DIR)/metadata.json ]; then \
		($(BADGELINK) fs mkdir $(APP_DIR)) || true; \
		for f in metadata.json icon16.png icon32.png icon64.png; do \
			if [ -f $(METADATA_DIR)/$$f ]; then ($(BADGELINK) fs upload $(APP_DIR)/$$f $(abspath $(METADATA_DIR))/$$f) || exit 1; fi; \
		done; \
	fi

install-sd: tpk-check-slug $(if $(filter $(BUILD)/application.bin,$(BIN)),build)
	for dir in /sd/apps $(SD_APP_DIR); do \
		($(BADGELINK) fs stat $$dir > /dev/null 2>&1) || ($(BADGELINK) fs mkdir $$dir); \
	done; \
	for f in metadata.json icon16.png icon32.png icon64.png; do \
		if [ -f $(METADATA_DIR)/$$f ]; then ($(BADGELINK) fs upload $(SD_APP_DIR)/$$f $(abspath $(METADATA_DIR))/$$f); fi; \
	done; \
	$(BADGELINK) fs upload $(SD_APP_DIR)/$(APP_EXECUTABLE) $(abspath $(BIN))
