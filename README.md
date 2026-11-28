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
└── scripts/
    └── build.py           # Recompila o entregável Riscplay em dist/
```

## Controles

| Ação | Teclado | Controle Riscplay |
|---|---|---|
| Escolher carro (menu) / Virar | `←` / `→` | Direcional Esq / Dir |
| Escolher pista (menu) | `↑` / `↓` | Direcional Cima / Baixo |
| Câmbio AUTO / MANUAL (menu) | `A` / `S` / `Q` / `E` | Quadrado / Triângulo / L1 / R1 |
| Iniciar / Acelerar | `Espaço`, `Enter`, `Z` ou `↑` | `X` ou Cima |
| Frear | `A`, `X` ou `↓` | Quadrado, Círculo ou Baixo |
| Nitro | `S` ou `Shift Dir` | Triângulo ou `R2` |
| Marchas (modo manual) | `E` (sobe) / `Q` (desce) | `R1` / `L1` |

> O contador de **FPS** aparece no canto superior direito do jogo (medido pelo relógio de 100 Hz).

## Como recompilar

```bash
# 1. Entregável Riscplay (navegador / Studio / FPGA — requer GCC RV32I + Pillow)
python3 scripts/build.py
python3 scripts/check.py   # opcional: orçamento, Studio e FPS nas 4 pistas

# 2. Executável nativo Linux (sem navegador — requer apenas gcc + libX11)
python3 native/build_native.py
```
