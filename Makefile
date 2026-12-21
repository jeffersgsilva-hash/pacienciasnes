ifeq ($(strip $(PVSNESLIB_HOME)),)
$(error "Please create an environment variable PVSNESLIB_HOME by following this guide: https://github.com/alekmaul/pvsneslib/wiki/Installation")
endif

ROMNAME := paciencia-snes

# Musica: modulo .it -> soundbank (smconv). Gere o .it com: python3 tools/gen_music.py
AUDIOFILES := music/bar.it music/bossa.it music/balada.it music/swing.it music/valsa.it
export SOUNDBANK := music/soundbank

include ${PVSNESLIB_HOME}/devkitsnes/snes_rules

SNESBRR := $(PVSNESLIB_HOME)/devkitsnes/tools/snesbrr

.PHONY: bitmaps all musics

SMCONVFLAGS := -s -o $(SOUNDBANK) -V -b 5
musics: $(SOUNDBANK).obj

all: musics bitmaps $(ROMNAME).sfc

$(ROMNAME).sfc: $(OFILES)

bitmaps: gfx/tileset.pic gfx/sprites.pic sfx/sfx_click.brr sfx/sfx_card.brr sfx/sfx_stack.brr sfx/sfx_error.brr sfx/sfx_win.brr

gfx/tileset.pic: gfx/tileset.png
	@echo convert tileset ... $(notdir $@)
	$(GFXCONV) -s 8 -o 16 -u 16 -p -m -R -i $<

gfx/sprites.pic: gfx/sprites.png
	@echo convert sprites ... $(notdir $@)
	$(GFXCONV) -s 16 -o 16 -u 16 -p -i $<

sfx/%.brr: sfx/%.wav
	@echo convert sound ... $(notdir $@)
	$(SNESBRR) -e $< $@

clean: cleanBuildRes cleanRom cleanGfx cleanAudio
	rm -f sfx/*.brr
