# DELVE - Amiga AGA roguelike. Cross-compiled with amiga-gcc inside podman.
IMAGE  = docker.io/stefanreinauer/amiga-gcc:latest
RUN    = podman run --rm --network=none -v $(CURDIR):/work:Z -w /work $(IMAGE)
# Kickstart 3.1 (A1200) ROM; override with: make run KICKSTART=/path/to/kick.rom
# Without one, FS-UAE's built-in AROS ROM ("internal") is used.
KICKSTART ?= $(or $(wildcard $(HOME)/Documents/bios/amiga-os-310-a1200.rom),internal)
CFLAGS = -O2 -m68020 -noixemul -fomit-frame-pointer -Wall -Wno-pointer-sign -Isrc -Igen
SRC    = $(wildcard src/*.c) gen/assets.c

all: hd/delve

gen/assets.c gen/assets.h: tools/convert.py tools/scenery.py assets/tiny_dungeon.png assets/font.ttf $(wildcard assets/sfx/*.raw)
	python3 -I tools/convert.py

hd/delve: $(SRC) $(wildcard src/*.h) gen/assets.h
	$(RUN) m68k-amigaos-gcc $(CFLAGS) $(SRC) -o hd/delve
	@ls -l hd/delve

run: hd/delve
	@test "$(KICKSTART)" = internal || test -f "$(KICKSTART)" || \
		{ echo "Kickstart ROM not found: $(KICKSTART)"; exit 1; }
	flatpak run net.fsuae.FS-UAE "$(CURDIR)/delve.fs-uae" \
		"--hard_drive_0=$(CURDIR)/hd" "--kickstart_file=$(KICKSTART)" &

clean:
	rm -f hd/delve gen/assets.c gen/assets.h

music:
	python3 -I tools/music_preview.py

.PHONY: all run clean music

# test build: a bot plays the game (for automated screenshots)
autoplay: $(SRC) $(wildcard src/*.h) gen/assets.h
	$(RUN) m68k-amigaos-gcc $(CFLAGS) -DAUTOPLAY $(SRC) -o hd/delve
