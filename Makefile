# OpenZako build script (32-bit Windows targets, cross-compiled with mingw-w64)
#
#   make            build both the clean DLL and the launcher
#   make dll        build dll/MiniGameAppBase.dll from src/
#   make launcher   build launcher/launcher.exe from launcher/
#   make clean      remove built files
#
# toolchain: i686-w64-mingw32-gcc

MINGW   ?= i686-w64-mingw32-gcc
CFLAGS  ?= -O2
DLL     := dll/MiniGameAppBase.dll
LAUNCH  := launcher/launcher.exe

.PHONY: all dll launcher clean

all: dll launcher

dll: $(DLL)

$(DLL): src/clean_loader.c src/lua_hook.c src/clean_loader.def
	$(MINGW) -shared $(CFLAGS) -o $@ src/clean_loader.c src/lua_hook.c src/clean_loader.def

launcher: $(LAUNCH)

$(LAUNCH): launcher/launcher.c
	$(MINGW) $(CFLAGS) -o $@ launcher/launcher.c

clean:
	rm -f $(DLL) $(LAUNCH)
