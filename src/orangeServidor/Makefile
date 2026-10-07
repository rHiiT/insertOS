# Servidor da tela "Conectar celular" do OrangeOS.
# No build do SO, a raiz chama `BUILD_DIR=<bin> make` dentro da toolchain do Onion
# (`make toolchain`), que define CROSS_COMPILE. No PC: `make` e `make run ROMS=...`.
CC = $(CROSS_COMPILE)gcc
CFLAGS ?= -O2
CFLAGS += -Wall -Wextra -I../orangeLauncher -I$(CIVETWEB)
# CivetWeb so com HTTP: sem SSL, CGI, Lua, Duktape, zlib e HTTP/2
CIVETWEB = ../../third-party/civetweb
CIVETWEB_FLAGS = -DNO_SSL -DNO_CGI -DNO_CACHING -w
LDLIBS = -lpthread -ldl

TARGET = orangeServidor
BUILD_DIR ?= .
# Objeto do CivetWeb fora do BUILD_DIR: no build do SO ele e a pasta bin do cartao
OBJ_DIR ?= /tmp/orangeServidor-obj
FONTE = ../../static/build/.tmp_update/res/fonts/DepartureMono-Regular.otf

all: $(BUILD_DIR)/$(TARGET)

$(OBJ_DIR)/civetweb.o: $(CIVETWEB)/civetweb.c $(CIVETWEB)/civetweb.h
	@mkdir -p $(OBJ_DIR)
	$(CC) -O2 $(CIVETWEB_FLAGS) -I$(CIVETWEB) -c -o $@ $<

$(BUILD_DIR)/$(TARGET): orangeServidor.c ../orangeLauncher/biblioteca.c ../orangeLauncher/biblioteca.h $(OBJ_DIR)/civetweb.o
	@mkdir -p $(BUILD_DIR)
	$(CC) $(CFLAGS) -o $@ orangeServidor.c ../orangeLauncher/biblioteca.c $(OBJ_DIR)/civetweb.o $(LDFLAGS) $(LDLIBS)

# Roda no PC na porta 8080, com estado e saves em /tmp.
run: $(BUILD_DIR)/$(TARGET)
	$(BUILD_DIR)/$(TARGET) --roms $(ROMS) --web res/conectar --fonte $(FONTE) --estado /tmp/orange_estado.txt \
		--recentes /tmp/orange_recentes.json --wifi /tmp/orange_wpa.conf --chave /tmp/orange_sgdb.key \
		--status /tmp/orange_servidor --porta 8080

clean:
	rm -rf $(BUILD_DIR)/$(TARGET) $(OBJ_DIR)

.PHONY: all run clean
