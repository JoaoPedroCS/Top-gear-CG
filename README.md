# Top Gear — Riscplay (DRV32)

Jogo de corrida pseudo-3D em C para o console **Riscplay** (CPU RISC-V **DRV32** / RV32I, PPU 320×180 e APU 4 canais).

## Como rodar nesta máquina

Todos os arquivos prontos ficam em `dist/` (já compilados, sem precisar de servidor nem GCC):

1. **Nativo no Linux (sem navegador — janela própria):**
   ```bash
   ./dist/topgear-linux
   ```
   *(Atalhos extras no modo nativo: `ESC` sai, `M` silencia/ativa o som.)*
2. **No navegador (entregável standalone — 1 clique):**
   - Abra **`dist/topgear.html`** no navegador, ou rode `./jogar.sh`.
3. **No Riscplay Studio ou FPGA (entregável para o professor):**
   - **`dist/topgear.riscplay.json`** — projeto completo para abrir no Riscplay Studio (já compilado, `dirty: false`).
   - **`dist/topgear.json.prog`** — pacote pronto para FPGA e `Riscplay_Player.html`.

> A versão nativa (`native/` → `dist/topgear-linux`) é uma camada isolada que compila os **mesmos** fontes de `src/` sem alterar nada no entregável de navegador/Riscplay.

## Estrutura simplificada

```text
Top-gear-CG/
├── jogar.sh               # Abre dist/topgear.html no navegador
├── README.md              # Este guia
├── AGENTS.md              # Guia rápido para agentes de IA
├── dist/                  # Arquivos prontos para rodar
│   ├── topgear-linux          # Executável nativo Linux (sem navegador)
│   ├── topgear.html           # Player standalone de navegador
│   ├── topgear.json.prog      # Pacote FPGA / Riscplay_Player.html
│   └── topgear.riscplay.json  # Projeto completo Riscplay Studio
├── src/                   # Código-fonte C do jogo (alvo DRV32 / RV32I)
├── native/                # Camada X11 + PulseAudio isolada para Linux nativo
├── assets/                # Sprites PNG, atlas.json e manifest.json (77 de 128 assets do Studio)
├── riscplay-studio/       # Cópia local (fora do Git): SDK, compilador web e emulador DRV32
└── scripts/
    ├── build.py           # Recompila o entregável Riscplay em dist/
    ├── check.py           # Gate: RAM, assets, Studio idêntico e FPS nas 4 pistas
    └── test_logic.py      # Testes de lógica no PC (tests/)
```

## Riscplay Studio

O `build.py` e o `check.py` esperam uma cópia do Studio em `riscplay-studio/`, na raiz do projeto. A pasta está no `.gitignore` (material de terceiros): quem clonar o repositório precisa colocá-la ali. Para abrir o editor web no PC:

```bash
cd riscplay-studio
python3 server.py --cross-prefix riscv64-elf-   # ajuste o prefixo ao seu GCC
```

Abra o endereço completo exibido no terminal (com a chave após `#key=`) e importe `dist/topgear.riscplay.json`. Sem servidor, `riscplay-studio/Riscplay_Player.html` abre o `dist/topgear.json.prog`.

## Controles

| Ação | Teclado | Controle Riscplay |
|---|---|---|
| Escolher opção (menus) | `↑` / `↓` | Direcional Cima / Baixo |
| Mudar valor no menu / Virar | `←` / `→` | Direcional Esq / Dir |
| Pausar / continuar | `Shift Esq` | `L2` |
| Iniciar / Acelerar | `Espaço`, `Enter`, `Z` ou `↑` | `X` ou Cima |
| Frear | `A`, `X` ou `↓` | Quadrado, Círculo ou Baixo |
| Nitro | `S` ou `Shift Dir` | Triângulo ou `R2` |

## Como jogar

- **Menu:** carro, pista, voltas (1–5), rivais (1–5) e assistência de freio (`FREIO AUTO/MANUAL`, em `AUTO` por padrão). `X` inicia. As marchas são sempre automáticas.
- **Pilotagem:** cada curva tem um limite de aderência. Rápido demais, os pneus cantam e o carro **sai de frente**; aliviar ou frear recupera. Frear com força tira parte da aderência: freie na reta, solte e vire.
- **Assistência de freio:** com ela ligada basta acelerar e virar; ela freia antes das curvas. Sem ela, quem freia tarde e leva mais velocidade na curva faz voltas mais rápidas.
- **Nitro:** além da velocidade, dá cerca de 7% a mais de velocidade nas curvas enquanto está ativo. A assistência de freio e o aviso `FREIE!` contam com isso e deixam de contar um pouco antes de o nitro acabar.
- **Aviso de curva:** no alto aparecem a seta e a intensidade (3 a 6); `FREIE!` piscando = freie agora. Na pista, três placas por fora antecedem cada curva.
- **Cenários:** cada país tem chão, névoa, céu, árvores e marcos próprios (deserto e cactos, palmeiras e Cristo, noite com cerejeiras e Fuji, campos e ciprestes).
- **Obstáculos:** árvores ficam longe do asfalto; bater tira cerca de 1/4 da velocidade. A grama é a punição principal.
- **Pit stop:** no fim de cada volta há uma via lateral à direita. Entre pela rampa do início (a zebra do meio vira mureta e não pode ser cruzada). Dentro dela a velocidade é limitada e o tanque enche **andando**, só com gasolina. Um tanque dura cerca de 2 voltas; `BOX!` pisca quando resta mais ou menos uma. Os rivais também param.
- **Pausa:** Continuar, Reiniciar ou Menu. Corrida, relógio e música ficam congelados.
- **Resultado:** classificação com tempos em segundos (o de quem não terminou é estimado), sua melhor volta e as opções Reiniciar ou Menu.

> O contador de **FPS** aparece no canto superior direito do jogo (medido pelo relógio de 100 Hz).

## Como recompilar

```bash
# 1. Entregável Riscplay (navegador / Studio / FPGA — requer GCC RV32I + Pillow)
python3 scripts/build.py
python3 scripts/check.py   # opcional: orçamento, Studio e FPS nas 4 pistas (requer Chrome/Chromium)
python3 scripts/test_logic.py   # testes de física, pit, menus e pausa (GCC do PC)
#    No Arch Linux: sudo pacman -S riscv64-elf-gcc riscv64-elf-newlib python-pillow

# 2. Executável nativo Linux (sem navegador — requer apenas gcc + libX11)
python3 native/build_native.py
```
