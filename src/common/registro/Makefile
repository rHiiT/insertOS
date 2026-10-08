# Registro de uso (registro.c): os programas compilam o registro.c junto
# (launcher, keymon, servidor). Aqui so o teste no PC, com ASan e UBSan:
#   make -C src/common/registro teste
CC = $(CROSS_COMPILE)gcc
CFLAGS = -O1 -g -Wall -Wextra -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all
SAIDA ?= /tmp/insert-teste-registro

teste: $(SAIDA)/teste_registro
	rm -rf $(SAIDA)/arquivos
	$(SAIDA)/teste_registro $(SAIDA)/arquivos
	python3 -I valida_jsonl.py $(SAIDA)/arquivos

$(SAIDA)/teste_registro: teste_registro.c registro.c registro.h
	@mkdir -p $(SAIDA)
	$(CC) $(CFLAGS) -o $@ teste_registro.c registro.c

clean:
	rm -rf $(SAIDA)

.PHONY: teste clean
