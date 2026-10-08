# Ambiente de desenvolvimento do insertOS no PC.
#
# Complementa a toolchain do Onion (aemiii91/miyoomini-toolchain), que compila
# para o Miyoo. Esta imagem roda o launcher no PC, gera os moldes de cartucho
# e formata o C igual ao workflow `format` do CI.
#
# Ubuntu 26.04: o clang-format 21 desta versao gera o mesmo diff que o CI.
FROM ubuntu:26.04

ENV DEBIAN_FRONTEND=noninteractive

RUN apt-get update && apt-get install -y --no-install-recommends \
        ca-certificates \
        clang-format \
        gcc \
        git \
        libc6-dev \
        libsdl-image1.2-dev \
        libsdl-ttf2.0-dev \
        libsdl1.2-dev \
        make \
        python3 \
        python3-pil \
    && rm -rf /var/lib/apt/lists/*

# O container roda com o UID do host (ver `make dev`): HOME gravavel para o
# git, e o repositorio montado marcado como seguro.
ENV HOME=/tmp
RUN git config --system --add safe.directory /workspace

# Sem tela no container: o SDL desenha em memoria. Para abrir a janela no
# host, `make dev-x11` repassa o DISPLAY e o socket do X.
ENV SDL_VIDEODRIVER=dummy

WORKDIR /workspace
CMD ["/bin/bash"]
