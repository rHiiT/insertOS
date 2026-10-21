# Motor do insertOS: frontend libretro proprio (docs/motor/levantamento.md).
# No PC: `make` e `make run CORE=... ROM=...`. No toolchain do Onion (raiz):
# `make with-toolchain CMD="-C src/insertMotor BUILD_DIR=/root/workspace/cache/motor-arm"`,
# que define CROSS_COMPILE. Ainda fora do build do SO: o launcher segue abrindo o RetroArch.
CC = $(CROSS_COMPILE)gcc
CFLAGS ?= -O2
# Fora do CFLAGS para valer tambem com `make CFLAGS="-g -fsanitize=address"`
AVISOS = -Wall -Wextra
INCLUDES = -I$(LIBRETRO) -I$(LAUNCHER) -I$(COMUM)
# libretro.h (MIT) copiado do RetroArch do submodulo third-party/RetroArch-patch
LIBRETRO = ../../include/libretro
# keymap.h (botoes do Miyoo) e simulador.h (janela e controle no PC)
LAUNCHER = ../insertLauncher
# Registro de uso (docs/registro.md), o mesmo do launcher e do keymon
COMUM = ../common
REGISTRO = $(COMUM)/registro/registro.c
LDLIBS = -lSDL -ldl -lm -lz

# No aparelho (toolchain com CROSS_COMPILE) o som sai pelo OSS do Onion
# (saida_oss.c), que precisa do MI_AO; no PC, pelo SDL (saida_sdl.c).
ifneq ($(CROSS_COMPILE),)
DEFINES = -DMOTOR_MIYOO
LDLIBS += -lmi_ao -lmi_gfx -lmi_sys -lmi_common -lpthread
endif

TARGET = insertMotor
BUILD_DIR ?= .

all: $(BUILD_DIR)/$(TARGET)

FONTES = $(filter-out teste_entrada.c teste_borrado.c,$(wildcard *.c))

$(BUILD_DIR)/$(TARGET): $(FONTES) $(wildcard *.h) $(LIBRETRO)/libretro.h $(LAUNCHER)/keymap.h $(LAUNCHER)/simulador.h $(REGISTRO)
	@mkdir -p $(BUILD_DIR)
	$(CC) $(CFLAGS) $(AVISOS) $(DEFINES) $(INCLUDES) -o $@ $(FONTES) $(REGISTRO) $(LDFLAGS) $(LDLIBS)

# Roda no PC: make run CORE=/tmp/gambatte_libretro.so ROM=/tmp/jogo.gb
run: $(BUILD_DIR)/$(TARGET)
	INSERT_ESCALA=$(or $(INSERT_ESCALA),2) $(BUILD_DIR)/$(TARGET) $(CORE) $(ROM)

clean:
	rm -f $(BUILD_DIR)/$(TARGET)

# Remapeamento de controles (entrada.c) e fundo borrado (borrado.c), sem aparelho
test: $(BUILD_DIR)/teste_entrada $(BUILD_DIR)/teste_borrado
	$(BUILD_DIR)/teste_entrada
	$(BUILD_DIR)/teste_borrado

$(BUILD_DIR)/teste_borrado: teste_borrado.c borrado.c borrado.h
	@mkdir -p $(BUILD_DIR)
	$(CC) $(CFLAGS) $(AVISOS) -o $@ teste_borrado.c borrado.c

$(BUILD_DIR)/teste_entrada: teste_entrada.c entrada.c entrada.h $(LIBRETRO)/libretro.h $(LAUNCHER)/keymap.h
	@mkdir -p $(BUILD_DIR)
	$(CC) $(CFLAGS) $(AVISOS) $(INCLUDES) -o $@ teste_entrada.c entrada.c -lSDL

.PHONY: all run clean test
