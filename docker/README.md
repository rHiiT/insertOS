# Ambientes Docker

O OrangeOS usa dois ambientes:

| Ambiente | Imagem | Para quê |
|---|---|---|
| **toolchain** | `aemiii91/miyoomini-toolchain` (do Onion, a mesma do CI) | Compilar para o Miyoo e gerar a imagem do SO |
| **dev** | `orangeos-dev`, construída a partir de [`dev.Dockerfile`](dev.Dockerfile) | Rodar o launcher no PC, gerar os moldes de cartucho, formatar o C |

## Instalar o Docker (uma vez)

```sh
sudo apt install docker.io docker-buildx
sudo usermod -aG docker $USER   # usar docker sem sudo; vale após novo login
```

## Uso

```sh
# ambiente dev
make dev-shell                                   # shell no container
make with-dev CMD="make -C src/orangeLauncher"   # compila o launcher para o PC
make with-dev CMD="make format"                  # clang-format igual ao CI
make with-dev CMD="make -C src/orangeLauncher res"  # regenera os moldes
make dev-x11                                     # shell com janela no host

# toolchain (ARM)
make toolchain                                   # shell na toolchain
make with-toolchain CMD=build                    # compila o SO inteiro
make with-toolchain CMD=release                  # gera o .zip instalável
```

Dentro do `dev-x11`, rode o launcher com janela:

```sh
cd src/orangeLauncher && make && make run ROMS=/workspace/caminho/das/roms
```

Se a janela não abrir, libere o X para containers locais no host: `xhost +local:`.

## Observações

- O container `dev` roda com o seu UID: os arquivos gerados ficam com você como dono.
- O `with-toolchain` do Onion roda como root, então `build/`, `dist/` e `release/` podem ficar com dono root. Para corrigir: `sudo chown -R $USER: build dist release cache`.
- Sem `dev-x11`, o SDL desenha em memória (`SDL_VIDEODRIVER=dummy`). Use `ORANGE_ROTEIRO` e `ORANGE_CAPTURA` para testar sem janela (ver o comentário de `tecla_roteiro` em `src/orangeLauncher/orangeLauncher.c`).
