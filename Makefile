# Makefile do PS2 (ps2sdk + gsKit). Compile com:  make   (dentro do container ps2dev/ps2dev)
EE_BIN = RaveEscape.elf
EE_SRC = src/
EE_OBJS = src/gml_core.o src/gml_parse.o src/gml_eval.o src/engine.o src/builtins.o src/data.o src/gfx_ps2.o src/main_ps2.o src/embed.o
EE_INCS += -Isrc -I$(PS2DEV)/gsKit/include -I$(PS2SDK)/ports/include
EE_LDFLAGS += -L$(PS2DEV)/gsKit/lib -L$(PS2SDK)/ports/lib
EE_LIBS += -lgskit -ldmakit -lpad -lpatches -lm -lc -lkernel
EE_CFLAGS += -O2 -G0 -Wno-unused-function -DPS2_BUILD

all: $(EE_BIN)

src/embed.o: src/embed.S data/game.bin data/tex.bin
	$(EE_CC) -I. -c src/embed.S -o src/embed.o

clean:
	rm -f $(EE_BIN) src/*.o

include $(PS2SDK)/samples/Makefile.pref
include $(PS2SDK)/samples/Makefile.eeglobal
