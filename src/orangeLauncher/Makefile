# Launcher do OrangeOS.
# No build do SO, a raiz chama `BUILD_DIR=<bin> make` dentro da toolchain do Onion
# (`make toolchain`), que define CROSS_COMPILE. No PC: `make` e `make run ROMS=...`.
CC = $(CROSS_COMPILE)gcc
CFLAGS ?= -O2
CFLAGS += -Wall -Wextra -I$(QRCODEGEN) -I$(CJSON)
QRCODEGEN = ../../third-party/qrcodegen
# cJSON le as respostas da API do SteamGridDB (sgdb.c)
CJSON = ../../include/cjson
LDLIBS = -lSDL -lSDL_ttf -lSDL_image -lm

TARGET = orangeLauncher
BUILD_DIR ?= .
FONTE = ../../static/build/.tmp_update/res/fonts/DepartureMono-Regular.otf

all: $(BUILD_DIR)/$(TARGET)

# Cada tela grande fica num modulo proprio (wifi.c, sgdb.c...); interface.h liga todos.
FONTES = $(wildcard *.c)

$(BUILD_DIR)/$(TARGET): $(FONTES) $(wildcard *.h) $(QRCODEGEN)/qrcodegen.c $(CJSON)/cJSON.c
	@mkdir -p $(BUILD_DIR)
	$(CC) $(CFLAGS) -o $@ $(FONTES) $(QRCODEGEN)/qrcodegen.c $(CJSON)/cJSON.c $(LDFLAGS) $(LDLIBS)

# Gera os moldes de cartucho (res/) a partir do pixel art em Python.
res:
	python3 -I tools/gerar_cartuchos.py res

# Roda no PC com uma pasta de ROMs de exemplo.
run: $(BUILD_DIR)/$(TARGET)
	$(BUILD_DIR)/$(TARGET) $(ROMS) res $(FONTE) /tmp/orange_cmd.sh /tmp/orange_estado.txt /tmp/orange_recentes.json

clean:
	rm -f $(BUILD_DIR)/$(TARGET)

.PHONY: all res run clean
