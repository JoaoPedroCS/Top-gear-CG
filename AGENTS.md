# AGENTS.md — Guia do Repositório Top-gear-CG

Instruções objetivas para agentes que forem manter ou evoluir este projeto.

## Visão geral
- **Entregável principal (professor / Riscplay):** CPU **DRV32** (RISC-V **RV32I / ILP32**, **sem** extensão M), RAM de programa **32 KiB** (limite útil `0x7000` = 28.672 bytes, reservando 4 KiB para pilha), PPU `320×180` com paleta de 256 cores (`255` = transparente) e APU de 4 canais.
- **Execução nativa local (opcional, sem navegador):** a pasta isolada `native/` compila os mesmos fontes de `src/` para `x86_64` Linux (X11 + PulseAudio via `dlopen`) gerando `dist/topgear-linux`, **sem alterar nenhum arquivo de `src/`** nem o entregável Riscplay.

## Mapa de arquivos
- `src/main.c` — loop principal, entrada, atualização de áudio (`riscplay_audio_update_time`) e cálculo de FPS via `hw_read_time_cs()`.
- `src/game.h` — `GameCtx g`, constantes, macros de botões (`BTN_*`) e protótipos.
- `src/track.h` / `src/track.c` — 4 pistas (`9600` unidades, 20 segmentos de 3 bytes `{comprimento/16, curva, relevo}`), `track_sample_smooth()` (transição de 128 unidades só com shifts) e `track_props_at()` (árvores a cada 256, 3 placas antes de curvas ≥ 3; **física e desenho usam a mesma função**). Curvas 5–6 vêm sempre depois de reta (testado).
- `src/physics.c` — física do jogador, esterço (`-16..+16`, mais lento em alta), **limite único de aderência** (`w = (speed>>3)²`; `drive_corner_w()`/`drive_allow_w()` alimentam subesterço, assistência de freio, aviso de curva, canto de pneu e rivais — constantes em `game.h`), combustível, pit stop, IA dos rivais e colisões.
- `src/render.c` — único arquivo de `src/` que inclui `console.h`; projeção em perspectiva real (1 linha de tela = 1 linha de pista, `z = PROJ_K / r`, descritor `Sprite` compacto de 8 bytes acessado via `SP_ADDR`/`SP_PAL`), batching na PPU, props/rivais projetados pelo `Z` exato com escala por degraus de sprites e recorte por crista, HUD, contador de FPS e telas de título/largada/chegada.
- `src/console.h`, `src/riscplay_audio.*`, `src/linker.ld`, `src/startup.S` — SDK oficial do Riscplay (**não alterar**).
- `assets/sprites/` + `assets/manifest.json` — PNGs (máx. `127×127`). O `manifest.json` lista só o que vai para a SDRAM (119 assets; o Studio aceita no máximo **128**). **A ordem importa:** horizontes (`hz_<país>_0..7`), chão (`roadline_*`, `grass_*` + sufixo `_bra/_jpn/_ita`) e árvores (`tree_near*`, `atlas_trees*`) são blocos iguais e contíguos, na ordem das pistas; `render.c` calcula os endereços (há `_Static_assert`). Em um atlas a paleta é compartilhada: use `ATLAS_STEP`.
- `assets/atlas.json` + `scripts/gen_atlas.py` — empacotam sprites pequenos em `atlas_*.png` e geram `src/atlas.h` com as **mesmas macros** (`X_ADDR`, `X_WIDTH`...). Os PNGs individuais continuam sendo as fontes: edite-os, não o atlas. Em membros de atlas, `X_WIDTH` é a largura **com margem**; a largura visível é `X_VIS_WIDTH`.
- `scripts/themes.py` + `scripts/gen_art.py` — cores de cada país; horizontes (a partir de `assets/sources/`), árvores típicas e sombra dos carros. Ordem para regenerar: `gen_labels.py`, `gen_hud.py`, `gen_art.py`, `gen_scaled.py`, `build.py`. Arte nova que mantém o tamanho do sprite não custa tempo de quadro.
- `scripts/gen_hud.py` — gera os sprites do HUD estilo Top Gear 2 (`hud_speedo_0/1.png`, `hud_gears.png`, `hud_fuel.png`, `hud_dots.png`, `bigdig_0..9.png`), os 4 minimapas fechados (`map_usa/bra/jpn/ita.png`) a partir de `TRACK_SEGS` e a tabela de coordenadas em `src/track_maps.h`.
- `scripts/gen_scaled.py` — gera os tamanhos intermediários de carros/árvores/placas (`*_w<N>.png`) e as tabelas `roadline_*.png` / `checker_line.png`.
- `scripts/gen_font.py` — fonte A–Z (`font_a.png`, `font_b.png`); no `render.c`, usar `draw_text()` para textos novos em vez de criar sprites. **Todo texto do jogo é em português**; acentos se escrevem antes da letra: `'` agudo, `~` til, `^` circunflexo (`"VOC^E"`, `"JAP~AO"`).
- `scripts/gen_labels.py` — rótulos do HUD que são imagem (`lbl_lap`, `lbl_gear`), balões do piloto e `font_accents.png`.
- `src/udiv64.c` — `__udivdi3` compacta (224 B em vez de 1,8 KiB), usada pelo SDK de áudio. Correta para qualquer operando.
- `scripts/build.py` — gera os atlas, compila `src/*.c` (RV32I), mostra a **RAM total (com BSS)** e gera `dist/topgear.riscplay.json`, `dist/topgear.json.prog` e `dist/topgear.html`.
- `scripts/check.py` — **gate obrigatório** (ver abaixo): 4 pistas, 3 voltas, **5 rivais**, pit, pausa e tela de resultado.
- `scripts/test_logic.py` + `tests/` — compila `physics.c`/`track.c` no PC (stubs de áudio e relógio) e testa menu, pit, IA, resultado e pausa, além do áudio nativo. Escreva o teste antes de mudar a física. `native/audio_native.c` reimplementa a API de áudio: ao usar uma função nova do SDK em `src/`, confira se a versão nativa tem o mesmo comportamento e rode `native/build_native.py`.
- `riscplay-studio/` — Riscplay Studio completo (cópia **local, no `.gitignore`**; material de terceiros, **não alterar nem commitar**): `server.py`/`asset_manager.py` (compilação e conversão de assets), `dist/core.js` (emulador DRV32 usado pelo `check.py`) e `sdk/` (idêntico aos arquivos do SDK em `src/`). Não precisa estar em `~/Downloads`.
- `native/` — shim isolado (`console.h`, `platform_x11.c`, `audio_native.c`, `build_native.py`) que gera `dist/topgear-linux`.

## Regras importantes
0. **Git:** a única branch é a `main`; não crie outras.
1. **Nunca quebre o entregável Riscplay:** qualquer ajuste de plataforma Linux fica exclusivamente em `native/`. `src/` deve continuar 100% compatível com o `server.py` do Riscplay Studio (`RV32I/ILP32`, `dirty: false`).
2. **`console.h` define funções não-`static`:** inclua `console.h` **somente em `src/render.c`**.
2b. **RAM quase no limite** (~228 B livres; não chame `set_backgound()` no alvo RISC-V: ela traz 248 B de `nes_palette`, use `fill_sky()`): `physics.c`, `render.c` e `track.c` usam `#pragma GCC optimize` para encolher; fora dos laços quentes prefira `*` (rotina compartilhada) a `mul_small` (inline). Meça com `build.py` a cada mudança.
3. **Sem divisão/multiplicação cara em loops críticos:** o DRV32 é `RV32I` puro (~2 M instr/s no Studio) — prefira bitshifts, a tabela `ROW_Z`, `row_for_dz()` (busca binária) e `mul_small(a, b)` com `b` pequeno e não-negativo.
3b. **Profundidade:** `g.player_z` é a posição real do carro (traseira). A câmera fica `PROJ_K / (CAR_ROW_Y - horizonte)` unidades atrás. Ranking, voltas, colisões e a linha de chegada usam esse mesmo `Z` — não reintroduza offsets só visuais.
3c. **Dados por linha:** `ROW_CX/ROW_FL/ROW_Y/ROW_H/ROW_CLIP` são indexados por `r` (y base = `BASE_HORIZON + r`, com deslocamento vertical por relevo em `ROW_Y` e oclusão por crista em `ROW_H`/`ROW_CLIP`; meia-largura `ROW_HALF_W(r)`). Não há `ROW_CV`: a classe da curva vai em `ROW_FL` (`FL_CURVE_R`/`FL_CURVE_L`), a mureta do pit vai como código de rampa `5` nos bits `FL_PIT_SHIFT`, e a fase quadriculada da largada usa `FL_CHECK_START`. Não crie vetores paralelos desnecessários. Nos loops quentes use `ppu_span()`.
3d. **Custo da PPU no Studio:** cada render é cobrado pelo tamanho da *última cópia executada* para o buffer; evite cópias grandes antes de muitos sprites pequenos (por isso o HUD é desenhado em faixas de 2 linhas e a grama em blocos ≤ 4 linhas). A física roda em passo fixo de 30 Hz (`main.c`).
4. **Sprites de curva dos carros:** `CAR_*_R1`/`R2` viram para a **esquerda** e `CAR_*_L1`/`L2` para a **direita** (já mapeado em `CAR_SPR` em `src/render.c`).
5. **Estados:** `TITLE`, `COUNT`, `RACE`, `FINISH` (`count_timer > 0` desacelerando; `0` tela de resultado) e `PAUSE`. Em `PAUSE` nada é simulado e `main.c` congela o relógio da música; o relógio da corrida é compensado em `resume_race()`.
6. **Pit:** constantes `PIT_*` em `game.h`. Dentro de `PIT_WALL_START_U..PIT_WALL_END_U` ninguém cruza `PIT_DIVIDER_X` (`pit_wall_clamp`), nem há colisão entre lados opostos. No desenho, a própria zebra direita é a mureta (não acrescente uma passada por linha: custou ~3,5 ms no pior quadro). `RIVAL_PIT_FUEL` precisa ser maior que o consumo da pior volta de um rival.
7. **Rivais ativos:** só `rivals[0..g.num_rivals-1]` (máximo `MAX_RIVALS`).
8. **Limites de `draw_solid`:** nunca copie mais pixels do que o sprite sólido possui na SDRAM (ex.: `STRIPE_WHITE` = `16×4`, `HUD_PANEL` = `127×22` → use `draw_panel()` para altura > 22 px).

## Build e verificação
Requisitos: Python 3 + Pillow, GCC RISC-V com multilib RV32I/ILP32 (`riscv-none-elf-`, `riscv64-unknown-elf-` ou `riscv64-elf-` no Arch) e Google Chrome/Chromium (só para o `check.py`).

```bash
python3 scripts/build.py          # gera entregável Riscplay em dist/ (html, json.prog, riscplay.json)
python3 scripts/test_logic.py     # testes de lógica no PC
python3 scripts/check.py          # gate: RAM, assets, Studio idêntico, 3 voltas nas 4 pistas a 30 FPS
python3 native/build_native.py    # gera executável nativo Linux em dist/topgear-linux
```
Antes de uma otimização que não deve mudar a imagem: `check.py --save-scenes DIR`; depois: `check.py --compare-scenes DIR` (deve dar 0 pixel diferente).
