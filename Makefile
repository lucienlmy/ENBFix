# Build ENBFix.asi with MinGW-w64 (x86_64).
# Linux:   make
# Windows (MSYS2 MinGW64 shell): make CC=gcc
CC      ?= x86_64-w64-mingw32-gcc
ifeq ($(CC),cc)
CC := x86_64-w64-mingw32-gcc
endif
MINHOOK := third_party/minhook
CFLAGS  := -O2 -Wall -I$(MINHOOK)/include
LDFLAGS := -shared -s -static-libgcc -Wl,--kill-at

SRCS := src/enbfix.c \
        $(MINHOOK)/src/buffer.c \
        $(MINHOOK)/src/hook.c \
        $(MINHOOK)/src/trampoline.c \
        $(MINHOOK)/src/hde/hde64.c

all: ENBFix.asi

ENBFix.asi: $(SRCS)
	@test -f $(MINHOOK)/include/MinHook.h || (echo "MinHook missing: MinHook sources not found"; exit 1)
	$(CC) $(CFLAGS) -o $@ $(SRCS) $(LDFLAGS)

clean:
	rm -f ENBFix.asi

.PHONY: all clean
