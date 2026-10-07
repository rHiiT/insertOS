# Prototipo do launcher. No PC: `make`. No aparelho: `make CROSS_COMPILE=arm-linux-gnueabihf-`
# dentro da toolchain do Onion (`make toolchain` na raiz).
CC = $(CROSS_COMPILE)gcc
CFLAGS ?= -O2
CFLAGS += -Wall -Wextra
LDLIBS = -lSDL -lSDL_ttf -lSDL_image -lm

TARGET = orangeLauncher
FONTE = ../../static/build/.tmp_update/res/fonts/DepartureMono-Regular.otf

$(TARGET): orangeLauncher.c tokens.h keymap.h
	$(CC) $(CFLAGS) -o $@ orangeLauncher.c $(LDLIBS)

# Gera os moldes de cartucho (res/) a partir do pixel art em Python.
res:
	python3 -I tools/gerar_cartuchos.py res

# Roda no PC com uma pasta de ROMs de exemplo.
run: $(TARGET)
	./$(TARGET) $(ROMS) res $(FONTE) /tmp/orange_cmd.sh /tmp/orange_estado.txt

clean:
	rm -f $(TARGET)

.PHONY: res run clean
