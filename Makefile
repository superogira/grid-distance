BUILD ?= build
PYTHON ?= python3
CROSS ?= arm-none-eabi-
HOST_CC ?= cc
VERSION := 0.2.0-map.4
CFILES := src/main.c src/grid.c src/map.c
HEADERS := src/grid.h src/map.h
MAP_INPUTS := $(wildcard map/*)
CFLAGS_ARM := -mcpu=cortex-m0plus -mthumb -Os -std=c11 -ffreestanding \
             -fno-builtin -fno-common -ffunction-sections -fdata-sections \
             -Wall -Wextra -Werror
CFLAGS_HOST := -O2 -std=c11 -Wall -Wextra -Werror

.PHONY: all test
all: $(BUILD)/GridDistance.app

$(BUILD):
	mkdir -p $@

$(BUILD)/GridDistance.elf: $(CFILES) $(HEADERS) src/app.ld sdk/app_api.h Makefile | $(BUILD)
	$(CROSS)gcc $(CFLAGS_ARM) -Isdk -fstack-usage -nostdlib -nostartfiles -T src/app.ld \
	    -Wl,--gc-sections,--build-id=none,--no-warn-rwx-segments,-Map=$(BUILD)/GridDistance.map \
	    $(CFILES) -lgcc -o $@

$(BUILD)/GridDistance.bin: $(BUILD)/GridDistance.elf
	$(CROSS)objcopy -O binary $< $@

$(BUILD)/world.bin: map/generate.py $(filter-out map/generate.py,$(MAP_INPUTS)) | $(BUILD)
	$(PYTHON) -I $< $@

$(BUILD)/GridDistance.app: $(BUILD)/GridDistance.bin $(BUILD)/world.bin sdk/pack_app.py sdk/app_api.h sdk/app_overlay.h
	$(PYTHON) -I sdk/pack_app.py $< $@ --name GridDistance --ver $(VERSION) --api-min 3 --vma 0x20000280 --assets $(BUILD)/world.bin

$(BUILD)/grid.so: src/grid.c src/grid.h | $(BUILD)
	$(HOST_CC) $(CFLAGS_HOST) -shared -fPIC $< -o $@

$(BUILD)/host/app_api.h: sdk/app_api.h tests/host_sdk.py
	$(PYTHON) -I tests/host_sdk.py $< $@

$(BUILD)/test_ui: tests/test_ui.c $(CFILES) $(HEADERS) $(BUILD)/host/app_api.h | $(BUILD)
	$(HOST_CC) $(CFLAGS_HOST) -Isrc -I$(BUILD)/host $(CFILES) $< -o $@

test: $(BUILD)/GridDistance.app $(BUILD)/grid.so $(BUILD)/test_ui
	$(PYTHON) -I tests/test_grid.py $(BUILD)/grid.so
	$(BUILD)/test_ui
	$(PYTHON) -I tests/check_app.py $(BUILD)/GridDistance.app $(BUILD)/GridDistance.bin $(BUILD)/world.bin
	$(CROSS)size -A $(BUILD)/GridDistance.elf
