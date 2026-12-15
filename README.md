# Paciência SNES (Edição Mario Paint Mouse)

Jogo de **Paciência (Klondike)** escrito do zero em C e Assembly 65816 para **Super Nintendo (SNES)** usando **PVSnesLib**, inspirado na estrutura lógica do projeto open-source em Unity (`paciencia-unity-main`, licença MIT) e projetado nativamente para o **SNES Mouse (Mario Paint)** — com suporte automático de *fallback* para o controle padrão na Porta 1 caso o mouse não esteja conectado.

## Recursos Implementados
- **Driver nativo do SNES Mouse (32-bit serial protocol):** Leitura direta dos registradores de hardware `$4016` / `$4017` após o V-Blank (bits 16..31 de deslocamento $\Delta X / \Delta Y$), detecção automática na Porta 1 ou Porta 2 e ajuste de sensibilidade (Lenta, Média, Rápida) pelo botão direito do mouse.
- **Dois modos de jogo (iguais ao projeto de referência):**
  - **Modo Iniciante:** Compra 1 carta por vez do monte (`M:1`).
  - **Modo Clássico:** Compra 3 cartas por vez (`M:3`).
- **Regras completas de Klondike:**
  - Embaralhamento Fisher-Yates com gerador LFSR de 16 bits alimentado pelo contador de frames e posição do cursor no clique inicial.
  - Movimentação de cartas individuais ou pilhas inteiras ordenadas (cores alternadas e ordem decrescente).
  - **Duplo clique** envia automaticamente a carta selecionada para a fundação correspondente (Ases até Reis).
  - Pontuação, contador de movimentos e botão rápido `NOVO` na barra superior.

## Estrutura do Projeto
```text
paciencia-snes/
├── Makefile          # Script de build para PVSnesLib + gfx4snes + wla-dx
├── hdr.asm           # Cabeçalho ROM LoROM (256 KB) e vetores de interrupção
├── hdr.inc           # Definições de mapa de memória SNES
├── data.asm          # Inclusão binária dos tilesets e paletas na ROM
├── gfx/
│   ├── tileset.png   # Tileset 4bpp (16 cores): cartas, naipes, verso, mesa e fonte HUD
│   └── sprites.png   # Sprites 4bpp (16x16): mãozinha estilo Mario Paint e seletor
└── src/
    ├── main.c        # Inicialização da PPU (Mode 1), renderização BG1 via DMA e OAM
    ├── mouse.h       # Interface do driver do SNES Mouse
    ├── mouse.c       # Leitura serial de 32 bits ($4016/$4017) e detector de duplo clique
    ├── solitaire.h   # Estruturas de dados do baralho, fundações e tableau
    └── solitaire.c   # Motor de regras do Paciência (embaralhamento, pilhas, vitória)
```

## Como Compilar a ROM (`.sfc`)
1. Instale o **PVSnesLib** e configure a variável de ambiente `PVSNESLIB_HOME`:
   ```bash
   export PVSNESLIB_HOME=/caminho/para/pvsneslib
   ```
2. Dentro da pasta `paciencia-snes`, execute:
   ```bash
   make
   ```
3. Será gerado o arquivo **`paciencia-snes.sfc`**, pronto para rodar em emuladores (**bsnes**, **Mesen**, **Snes9x** — habilite *SNES Mouse* na Porta 1 ou Porta 2) ou diretamente no Super Nintendo real via **SD2SNES / FXPak Pro / EverDrive** usando o mouse original do *Mario Paint*.
