# Launcher do insertOS.
# No build do SO, a raiz chama `BUILD_DIR=<bin> make` dentro da toolchain do Onion
# (`make toolchain`), que define CROSS_COMPILE. No PC: `make` e `make run ROMS=...`.
CC = $(CROSS_COMPILE)gcc
CFLAGS ?= -O2
CFLAGS += -Wall -Wextra -I$(QRCODEGEN) -I$(CJSON) -I$(COMUM) -I../../include
QRCODEGEN = ../../third-party/qrcodegen
# cJSON le as respostas da API do SteamGridDB (sgdb.c)
CJSON = ../../include/cjson
# Rotinas do sistema que o keymon tambem usa (brilho, volume): sistema.c e comum.c
COMUM = ../common
# Registro de uso (docs/registro.md), o mesmo do keymon e do servidor
REGISTRO = $(COMUM)/registro/registro.c
# Cartucho 3D (o bootScreen usa o mesmo): src/common/cartucho3d
CARTUCHO3D = $(COMUM)/cartucho3d/cartucho3d.c
# -ldl: a libsqlite3 das horas jogadas abre so quando preciso (atividade.c)
LDLIBS = -lSDL -lSDL_ttf -lSDL_image -lm -ldl -lpthread

# Na toolchain do aparelho (CROSS_COMPILE definido) as rotinas do sistema
# mexem no hardware; no PC ficam so na memoria (sistema.h).
ifneq ($(CROSS_COMPILE),)
CFLAGS += -DPLATFORM_MIYOOMINI
endif

TARGET = insertLauncher
BUILD_DIR ?= .
FONTE = ../../static/build/.tmp_update/res/fonts/DepartureMono-Regular.otf

all: $(BUILD_DIR)/$(TARGET)

# Cada tela grande fica num modulo proprio (wifi.c, sgdb.c...); interface.h liga todos.
FONTES = $(wildcard *.c)

$(BUILD_DIR)/$(TARGET): $(FONTES) $(wildcard *.h) $(QRCODEGEN)/qrcodegen.c $(CJSON)/cJSON.c $(REGISTRO) $(CARTUCHO3D) $(wildcard $(COMUM)/cartucho3d/*.h)
	@mkdir -p $(BUILD_DIR)
	$(CC) $(CFLAGS) -o $@ $(FONTES) $(QRCODEGEN)/qrcodegen.c $(CJSON)/cJSON.c $(REGISTRO) $(CARTUCHO3D) $(LDFLAGS) $(LDLIBS)

# Gera o cartucho 3D (../common/cartucho3d/cartucho3d_modelo.h e res/) a partir do modelo em tools/.
res:
	python3 -I tools/gerar_cartucho3d.py tools/cartucho-3d.obj res/cartucho-3d.png .

# Roda no PC com uma pasta de ROMs de exemplo.
run: $(BUILD_DIR)/$(TARGET)
	$(BUILD_DIR)/$(TARGET) $(ROMS) res $(FONTE) /tmp/insert_cmd.sh /tmp/insert_estado.txt /tmp/insert_recentes.json

clean:
	rm -f $(BUILD_DIR)/$(TARGET)

.PHONY: all res run clean
