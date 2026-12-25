# PS5-JB-Welcome-Notify — PS5 Payload SDK build

PS5_HOST ?= ps5
PS5_PORT ?= 9021

ifndef PS5_PAYLOAD_SDK
    $(error PS5_PAYLOAD_SDK is undefined)
endif

_SPACE := $(empty) $(empty)
_SDK_MK := $(subst $(_SPACE),\$(_SPACE),$(PS5_PAYLOAD_SDK))/toolchain/prospero.mk
include $(_SDK_MK)

ELF := PS5-JB-Welcome-Notify.elf

CFLAGS := -Wall -Wextra -Werror -O2 -Iinclude
LDFLAGS := -lSceNotification -lSceUserService

.PHONY: all clean test

all: $(ELF)

$(ELF): src/main.c src/dds_png.c include/notify.h include/dds_png.h include/profile_icon.h
	$(CC) $(CFLAGS) -o $@ src/main.c src/dds_png.c $(LDFLAGS)

clean:
	rm -f $(ELF)

test: $(ELF)
	$(PS5_DEPLOY) -h $(PS5_HOST) -p $(PS5_PORT) $<
