# Estado do trabalho — 27/11/2026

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
- **Próximo passo:** trilha visual/CG (Fase 3) concluída; aguardando o usuário escolher o próximo passo (ex.: liberar RAM antes da Fase 2 — realismo de pilotagem, testar na FPGA real, ou ajustes finos).
- **Orçamento:** **904 B** livres (~400 B acima da margem de 500 B), **80 / 128** assets.

## Forma de trabalho pedida
- Executar por etapas e perguntar **antes de começar a próxima**.
- Durante uma tarefa, **não fazer perguntas**: decidir, registrar e relatar no fim.
- Um commit por item na `melhorias`, **sem push**.
- Pit: o carro abastece andando na via lateral.

## Última verificação (`scripts/check.py`, emulador do Studio)

| Métrica | Fim da Fase 0 | Depois do Sprint 1 | Depois do 3.1 | Depois do 3.2 | Depois do 3.3 |
|---|---|---|---|---|---|
| RAM livre (de 28.672 B, contando o BSS) | 8.368 B | 4.512 B | 3.888 B | 1.616 B | **904 B** |
| Assets no Studio (de 128) | 77 | 77 | 78 | 78 | **80** |
| Pior quadro (de 33,3 ms) | 28,8 ms | 29,5 ms | 32,1 ms | 33,2 ms | **30,5 ms** (USA) |

- 4 pistas, 3 voltas, **5 rivais**, com pit, pausa e tela de resultado (piloto automático): nenhum quadro abaixo de 30 FPS (`0.0%` quadros lentos, `30.4–30.5 FPS`).
- Compilação e conversão de assets do Studio idênticas às do `dist/`.
- SDK (`console.h`, `riscplay_audio.*`, `linker.ld`, `startup.S`) sem alterações.
- `scripts/test_logic.py`: **152** verificações de lógica e o teste do áudio nativo, sem falhas.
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
