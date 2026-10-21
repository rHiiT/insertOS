INCLUDE_CJSON=1
INCLUDE_SHMVAR=1
include ../common/config.mk

# Cartucho 3D girando no boot: o mesmo rasterizador do launcher
CFILES := $(CFILES) ../common/cartucho3d/cartucho3d.c

TARGET = bootScreen
LDFLAGS := $(LDFLAGS) -lSDL -lSDL_image -lSDL_ttf -lSDL_rotozoom -lm

include ../common/commands.mk
include ../common/recipes.mk
