# Geometry Dash for Wii U (wut + SDL2).
#   make          game (.rpx), assets (out/content) and the bundle (out/GeometryDashWiiU.wuhb)
#   make rpx      only the executable
#   make assets   only the content folder
.DEFAULT_GOAL := all
include $(DEVKITPRO)/wut/share/wut_rules

BUILD := build
OUTPUT := out
TARGET := GeometryDashWiiU
CONTENT := $(OUTPUT)/content

# (the online code is compat/network.c, over the Wii U's own sockets)
GAME := $(shell find source/ -name '*.c' | sort)
SOURCES := $(GAME) $(wildcard compat/*.c) $(wildcard src/*.c) libraries/color.c vendor/cjson/cJSON.c
OBJECTS := $(addprefix $(BUILD)/,$(SOURCES:.c=.o))

CPPFLAGS := -D__WIIU__ -D__WUT__ -Isrc -Ivendor -Icompat -Icompat/include -Isource -Ilibraries \
            -I$(WUT_ROOT)/include $(addsuffix /include,$(addprefix -I,$(PORTLIBS))) \
            -I$(PORTLIBS_PATH)/wiiu/include/SDL2
CFLAGS := $(MACHDEP) -O2 -std=gnu11 -Wall -Wno-unused-variable -Wno-unused-function \
          -Wno-unused-but-set-variable -ffunction-sections -fdata-sections
SEARCH_BUILD ?= 1
ifeq ($(SEARCH_BUILD),1)
CPPFLAGS += -DWIIU_ONLINE_SEARCH
endif
WRAPPED := fopen open stat opendir access remove unlink rename mkdir strcmp _ZN2nn5swkbd6DrawTVEv
comma := ,
LDFLAGS := $(RPXSPECS) $(MACHDEP) -Wl,--gc-sections $(addprefix -Wl$(comma)--wrap=,$(WRAPPED))
LIBPATHS := -L$(WUT_ROOT)/lib $(addsuffix /lib,$(addprefix -L,$(PORTLIBS)))
LIBS := -lSDL2 -lmpg123 -lz -lwut -lm
# python3 with Pillow (Linux, WSL, macOS). On Windows, in devkitPro's MSYS2
# shell, the Python launcher "py" (python3 there is the Microsoft Store's
# stub): on the PATH, or where python.org's installer puts it (the MSYS2
# shell doesn't see Windows' PATH unless MSYS2_PATH_TYPE=inherit)
PYTHON ?= $(shell \
	if python3 -c "import PIL" >/dev/null 2>&1; then echo python3; \
	elif command -v py >/dev/null 2>&1; then echo py -3; \
	else for p in "$$(cygpath -u "$$LOCALAPPDATA" 2>/dev/null)/Programs/Python/Launcher/py.exe" /c/Windows/py.exe; do \
		if [ -f "$$p" ]; then echo "\"$$p\" -3"; exit 0; fi; done; echo python3; fi)
CONTENT_INPUTS := $(shell find assets/gfx assets/hd assets/romfs) \
                  tools/build_assets.py tools/gdsheet.py tools/mkatlas.py

WUHB_FLAGS := --content=$(CONTENT) --name="Geometry Dash" --short-name="Geometry Dash" \
              --author="Geometry Dash Wii U port" --icon=assets/wiiu/icon.png \
              --tv-image=assets/wiiu/splash_tv.png --drc-image=assets/wiiu/splash_drc.png

.PHONY: all rpx assets clean
all: $(OUTPUT)/$(TARGET).wuhb
rpx: $(OUTPUT)/$(TARGET).rpx

$(BUILD)/%.o: %.c Makefile
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

$(OUTPUT)/$(TARGET).elf: $(OBJECTS)
	@mkdir -p $(dir $@)
	$(CC) $^ $(LDFLAGS) $(LIBPATHS) $(LIBS) -o $@

$(OUTPUT)/$(TARGET).rpx: $(OUTPUT)/$(TARGET).elf
	elf2rpl $< $@

$(CONTENT)/.stamp: $(CONTENT_INPUTS)
	$(PYTHON) tools/build_assets.py $(CONTENT)
	@touch $@

assets:
	$(PYTHON) tools/build_assets.py $(CONTENT)
	@touch $(CONTENT)/.stamp

# the boot sound the Wii U Menu plays for the title (Aroma reads it from the
# bundle's meta/; wuhbtool can't put it there, tools/wuhb_add.py does)
BOOT_SOUND := assets/wiiu/bootSound.btsnd

$(OUTPUT)/$(TARGET).wuhb: $(OUTPUT)/$(TARGET).rpx $(CONTENT)/.stamp $(wildcard $(BOOT_SOUND)) assets/wiiu/splash_tv.png assets/wiiu/splash_drc.png
	wuhbtool $< $@.tmp $(WUHB_FLAGS)
	@if [ -f $(BOOT_SOUND) ]; then \
		$(PYTHON) tools/wuhb_add.py $@.tmp $@ meta/bootSound.btsnd=$(BOOT_SOUND) && rm -f $@.tmp; \
	else mv -f $@.tmp $@; fi

-include $(OBJECTS:.o=.d)

clean:
	rm -rf $(BUILD) $(OUTPUT)
