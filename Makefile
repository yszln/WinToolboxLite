# WinToolboxLite build. Needs MinGW-w64 (gcc, windres, make), e.g. w64devkit or MSYS2 UCRT64.
CC      ?= gcc
WINDRES ?= windres

BUILD   := build
TARGET  := $(BUILD)/WinToolboxLite.exe
RES_OBJ := $(BUILD)/app.res.o

SRCS := \
	src/main.c \
	src/core/toolbox.c \
	src/core/panel.c \
	src/core/runner.c \
	src/core/update.c \
	src/tools/registry.c

HEADERS := $(shell find src -name '*.h')

CFLAGS  := -std=gnu11 -O2 -Wall -Wextra -Isrc -DUNICODE -D_UNICODE \
           -finput-charset=UTF-8 -fexec-charset=UTF-8
LDFLAGS := -municode -mwindows -static -s
LIBS    := -lshell32 -lole32 -luser32 -lgdi32 -lshlwapi -lcomctl32 -ladvapi32 -lwinhttp

.PHONY: all clean

all: $(TARGET)

$(BUILD):
	mkdir -p $(BUILD)

$(RES_OBJ): res/app.rc res/app.manifest assets/icon.ico src/resource.h src/version.h | $(BUILD)
	$(WINDRES) -I src -O coff res/app.rc -o $@

$(TARGET): $(SRCS) $(HEADERS) $(RES_OBJ) | $(BUILD)
	$(CC) $(CFLAGS) $(SRCS) $(RES_OBJ) $(LDFLAGS) $(LIBS) -o $@

clean:
	rm -rf $(BUILD)
