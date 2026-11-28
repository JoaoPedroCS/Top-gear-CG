# Estado do trabalho — 28/11/2026

## Git
**A única branch é a `main`** (pedido do usuário). Sem push até o usuário pedir.

## Ajustes depois do primeiro teste
- Assistência de freio mais solta (`ASSIST_TRIM 4`, `ASSIST_PLAN_DECEL 7`): perde 1,2–2,1% por volta para o piloto hábil (antes 3,4–6,1%).
- Sprites estranhos da via dos boxes (`pit_wall`, `pit_lane`) removidos.
- Jogo todo em português (acentos em `draw_text`, `scripts/gen_labels.py`).

## Nitro com aderência
- `NITRO_GRIP_SHIFT 3` (~7% a mais em curva); `drive_allow_w(..., nitro_reach)` só conta o bônus nas curvas alcançadas com `NITRO_MARGIN` ticks sobrando. Rivais não usam.
- Rivais ajustados: `RIVAL_PACE` 444–468, `RIVAL_TRIM 4`.
- Pontos vivos saíram dos blocos de grama repetidos (formavam colunas).
- `fill_sky()` no `render.c` dispensa o `nes_palette` do SDK: **228 B** de RAM livres; pior quadro 32,8 ms.

## IA mais competitiva
- Rivais: ritmo 440–464 (antes 375–427), saída de curva `RIVAL_ACCEL 4` (antes 2), `RIVAL_TRIM 5`. Limite de curva e velocidade seguem o carro do jogador.
- `test_rivals_are_competitive` (3 voltas, 3 rivais, com box e nitro, 16 combinações): rivais entre −4,1% e +1,4% do piloto assistido.
- RAM livre agora: **24 B**.

## Gráficos (feito)
- Chão, asfalto e névoa por país; árvores típicas; céus em degradê com nuvens/estrelas e camada distante; horizontes de 8 ladrilhos com marcos; sombra sob os carros.
- Endereços por conta em vez de tabelas (blocos contíguos no manifesto) para caber na RAM.
- Orçamento: **44 B** de RAM livres, **113 / 128** assets, pior quadro **32,3 de 33,3 ms** no emulador.
- **Falta:** ver na FPGA real e no executável Linux; qualquer código novo precisa primeiro liberar RAM.

## Direção e física
Spec: `docs/superpowers/specs/2026-11-28-driving-physics-design.md`.
- Limite único de aderência com subesterço; assistência de freio no lugar do câmbio manual (padrão ON); aviso de curva no HUD e placas antes das curvas; árvores esparsas e afastadas, batidas leves; voltas de 9600 unidades (~50–60 s); rivais freiam para as curvas.
- Pilotos automáticos (16 combinações pista × carro): assistido nunca sai da pista; sem assistência com freio tardio é 3,4–6,1% mais rápido; sem frear sai nas curvas.
- RAM: **76 B livres** (a meta de ~500 B de folga **não** foi atingida). Pior quadro no emulador: **32,9 de 33,3 ms** (antes 30,9).
- **Falta:** jogar de verdade para ajustar a sensação; testar na FPGA (folga de tempo pequena).

---

# Histórico — 27/11/2026

## Onde parou
- **Fase 0** do `PLANO_DE_MELHORIAS.md`: concluída (commit `v0`).
- **Sprint 1 da Fase 1: concluído** (menu, pit, resultado, pausa). Detalhes e orçamento no `PLANO_DE_MELHORIAS.md`.
- **Rótulos de atributos no menu inicial:** concluído (`SPEED`, `ACCEL`, `GRIP`, `FUEL` com trilho escuro).
- **Fase 3 — Item 3.1 (Detalhes gravados na pista e névoa de profundidade): concluído:**
  - `scripts/gen_scaled.py`: `roadline_light.png` e `roadline_dark.png` com granulado no asfalto, marcas de pneu, faixas contínuas de borda, zebra 3D com sombra na grama e 5 faixas de névoa até o horizonte; `grass_fog.png` (`124×40`) para casar com a grama externa nas 5 faixas de névoa.
  - `src/render.c`: `draw_grass_band()` para grama clara em primeiro plano e grama com névoa nas faixas distantes (`r = 3..33`), faixa do horizonte com névoa máxima e bordas brancas contínuas nas linhas largas inferiores.
- **Fase 3 — Item 3.2 (Morros reais com crista e efeito na velocidade): concluído:**
  - `src/track.h` / `src/track.c`: `TrackCursor` unificado (`track_cursor_sample` / `track_cursor_sample_fast`) retornando curvatura e declive em um único passo.
  - `src/render.c`: integração vertical do relevo por fatia (`ROW_Y`, `ROW_H`, `ROW_CLIP`) com oclusão de crista, preenchimento de vales e recorte de baixo para cima (`draw_sprite_clipped`) para rivais e props atrás da crista; interpolação a cada 2 linhas (`r = 18..98`) e fusão de laços mantendo 30 FPS.
  - `src/physics.c` / `tests/test_cases.h`: subida reduz velocidade máxima e aceleração, descida aumenta (`test_hills_affect_speed`).
- **Fase 3 — Item 3.3 (Itens visuais menores): concluído:**
  - `scripts/gen_scaled.py` / `assets/manifest.json`: setas direcionais nas placas de curva (`sign_near.png` + tamanhos `w17`/`far`/`w8`), espelhadas por hardware (`flip_x`) nas curvas à esquerda, e placa de aviso de pit (`sign_pit.png` + `sign_pit_far.png`) antes de `PIT_START_U`.
  - `src/game.h` / `src/physics.c` / `tests/test_cases.h`: campo `g.braking` (`test_brake_flag`) para acender as luzes de freio do jogador.
  - `src/render.c`: luzes de freio (`BAR_RED`), tremor do carro por batida/grama/zebra, placas direcionais/pit, remoção de divisões no `draw_rival`/`props` e caminho rápido `ppu_span` na via lateral do pit (baixando o pior quadro para **30,5 ms**).
  - Não incluídos para preservar RAM e folga de 30 FPS: identidade de terreno por país (exigiria vários pares extras de `roadline_*.png`), pórtico de largada, céu em degradê e chuva.
- **Limpeza de RAM (Etapa A, idêntica pixel a pixel): concluída** (`c6e539f`):
  - `Sprite` compactado de 12 B para 8 B (`SP_ADDR`/`SP_PAL`), remoção de código morto (`g.hill_y_fp`, `track_is_start_line`), `ROW_CV` dobrado nos bits `FL_CURVE_R`/`FL_CURVE_L` de `ROW_FL` (com mureta como código 5 na rampa e `FL_CHECK_START` no bit 4 das linhas de largada), e helper compartilhado `fill_rows()`.
  - Economia medida: **904 B → 1.808 B livres (+904 B)**, 0 pixel diferente em todas as 10 cenas.
- **Fase 2 — Sensação de pilotagem arcade (Etapa B): concluída:**
  - `2.1` (`e46064b`): inércia lateral suave (`g.lat_vel` em ponto fixo `<< 2`, filtro `>> 1`) e derrapagem leve (`g.sliding`) com fumaça e som nas curvas rápidas.
  - `2.4` (`c37a6cf`): vácuo atrás dos rivais (`g.draft` `0..32`), somado à velocidade máxima.
  - `2.6` (`bdd80e8`): superfícies — grama reduz esterço pela metade (exceto na rampa asfaltada do pit) e zebra acima de 300 vibra com leve atrito e som.
  - `2.5` (`d4c1160`): colisão com árvores e placas (`|x| >= 140`, cada 64 unidades, ignorando a faixa/entrada do pit à direita).
  - `2.7` (`6068c8d`): câmbio manual — barra de RPM pisca na faixa ideal de troca e troca no tempo certo dá `g.shift_boost` (+1 aceleração por ~1 s).
- **Próximo passo:** aguardando escolha do usuário; próximos candidatos se liberar mais RAM: **2.2** (transferência de peso), **2.3** (personalidade da IA) e **1.5** (minimapa), ou teste real na FPGA / Linux.
- **Orçamento:** **1.132 B** livres (~632 B acima da margem de 500 B), **80 / 128** assets.

## Forma de trabalho pedida
- Executar por etapas e perguntar **antes de começar a próxima**.
- Durante uma tarefa, **não fazer perguntas**: decidir, registrar e relatar no fim.
- Um commit por item na `melhorias`, **sem push**.
- Pit: o carro abastece andando na via lateral.

## Última verificação (`scripts/check.py`, emulador do Studio)

| Métrica | Depois do 3.3 | Após Etapa A (RAM) | Após Fase 2 (2.1/2.4/2.6/2.5/2.7) |
|---|---|---|---|
| RAM livre (de 28.672 B, contando o BSS) | 904 B | 1.808 B | **1.132 B** |
| Assets no Studio (de 128) | 80 | 80 | **80** |
| Pior quadro (de 33,3 ms) | 30,5 ms | 30,5 ms | **30,9 ms** (Brasil) |

- 4 pistas, 3 voltas, **5 rivais**, com pit, pausa e tela de resultado (piloto automático): nenhum quadro abaixo de 30 FPS (`0.0%` quadros lentos, `30.3–30.4 FPS`). Obs.: após 2.5 o piloto automático às vezes sai da pista e bate em árvores/placas, levando ~400 quadros a mais em Brasil/Japão/Itália (comportamento esperado com colisões ativas; `check.py` segue passando com folga).
- Compilação e conversão de assets do Studio idênticas às do `dist/`.
- SDK (`console.h`, `riscplay_audio.*`, `linker.ld`, `startup.S`) sem alterações.
- `scripts/test_logic.py`: **165** verificações de lógica e o teste do áudio nativo, sem falhas.
- `dist/topgear-linux`: recompilado sem avisos/erros.

## Git e ambiente
- Branch de trabalho: `melhorias`, à frente de `origin/melhorias`, sem push. A `main` está igual à `origin/main`. **Conferir a branch antes de commitar:** no Sprint 1 o repositório estava na `main` e os commits precisaram ser movidos.
- `riscplay-studio/` é uma cópia local no `.gitignore` (não commitar); `build.py` e `check.py` usam essa cópia.
- Ambiente: Arch, `riscv64-elf-gcc` 16.2.0, Pillow 13, Google Chrome.

## Pendências
1. Testar `dist/topgear.json.prog` na **FPGA real**: FPS, linhas espelhadas da pista, atlas, cores e áudio. O tempo de PPU do emulador é aproximado.
2. Jogar de verdade (duração do tanque, entrada no pit no teclado, dificuldade com 5 rivais) e ouvir o som, inclusive na pausa, no navegador e no Linux.

## Para retomar
```bash
python3 scripts/build.py        # gera dist/
python3 scripts/test_logic.py   # testes de lógica e áudio nativo
python3 scripts/check.py        # gate completo
python3 native/build_native.py  # executável Linux
```
- Cenas de referência do fim do Sprint 1: `~/.cache/topgear-dev/sprint1/pause` (fora do repositório).
