# Servidor da tela "Conectar celular" do insertOS.
# No build do SO, a raiz chama `BUILD_DIR=<bin> make` dentro da toolchain do Onion
# (`make toolchain`), que define CROSS_COMPILE. No PC: `make` e `make run ROMS=...`.
CC = $(CROSS_COMPILE)gcc
CFLAGS ?= -O2
CFLAGS += -Wall -Wextra -I../insertLauncher -I../common -I$(CIVETWEB)
# CivetWeb so com HTTP: sem SSL, CGI, Lua, Duktape, zlib e HTTP/2
CIVETWEB = ../../third-party/civetweb
CIVETWEB_FLAGS = -DNO_SSL -DNO_CGI -DNO_CACHING -w
# zlib: zip do backup dos saves e da atualizacao. No cartao ela vem em miyoo/lib.
LDLIBS = -lpthread -ldl -lz

TARGET = insertServidor
BUILD_DIR ?= .
# Objeto do CivetWeb fora do BUILD_DIR: no build do SO ele e a pasta bin do cartao
OBJ_DIR ?= /tmp/insertServidor-obj
FONTE = ../../static/build/.tmp_update/res/fonts/DepartureMono-Regular.otf

all: $(BUILD_DIR)/$(TARGET)

$(OBJ_DIR)/civetweb.o: $(CIVETWEB)/civetweb.c $(CIVETWEB)/civetweb.h
	@mkdir -p $(OBJ_DIR)
	$(CC) -O2 $(CIVETWEB_FLAGS) -I$(CIVETWEB) -c -o $@ $<

# Fontes do servidor (insertServidor.c, rotas_*.c, registro_servidor.c) e as
# comuns: regras da biblioteca e horas jogadas (do launcher) e registro de uso
# (docs/registro.md).
FONTES = $(wildcard *.c) ../insertLauncher/biblioteca.c ../insertLauncher/atividade.c ../common/registro/registro.c

$(BUILD_DIR)/$(TARGET): $(FONTES) $(wildcard *.h) ../insertLauncher/biblioteca.h ../insertLauncher/atividade.h ../common/registro/registro.h $(OBJ_DIR)/civetweb.o
	@mkdir -p $(BUILD_DIR)
	$(CC) $(CFLAGS) -o $@ $(FONTES) $(OBJ_DIR)/civetweb.o $(LDFLAGS) $(LDLIBS)

# Roda no PC na porta 8080, com estado e saves em /tmp. O relogio do PC
# nunca muda: INSERT_RELOGIO_ARQ so anota o que o console faria.
# Cartao falso em /tmp/insert_cartao (BIOS e atualizacao nunca saem dele).
run: $(BUILD_DIR)/$(TARGET)
	@mkdir -p /tmp/insert_cartao
	INSERT_RELOGIO_ARQ=/tmp/insert_relogio.txt $(BUILD_DIR)/$(TARGET) --roms $(ROMS) --web res/conectar \
		--fonte $(FONTE) --estado /tmp/insert_estado.txt \
		--recentes /tmp/insert_recentes.json --chave /tmp/insert_sgdb.key \
		--status /tmp/insert_servidor --porta 8080 --wifi /tmp/insert_wpa_supplicant.conf \
		--fotos /tmp/insert_fotos --logs /tmp/insert_logs --fuso /tmp/insert_tz \
		--raiz /tmp/insert_cartao

clean:
	rm -rf $(BUILD_DIR)/$(TARGET) $(OBJ_DIR)

.PHONY: all run clean
