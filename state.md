# Estado do trabalho — 27/11/2026

## Onde parou
- **Fase 0** do `PLANO_DE_MELHORIAS.md`: implementada e aprovada no emulador. Falta o teste na FPGA.
- **Sprint 1 da Fase 1: concluído** (menu, pit, resultado, pausa), um commit por item, sem push. Detalhes e orçamento no `PLANO_DE_MELHORIAS.md`.
- **Próximo passo: perguntar ao usuário** antes de iniciar outro sprint (o minimapa ficou para o Sprint 3).
- Forma de trabalho pedida: executar fase por fase e **perguntar antes de passar à próxima**.

## Resultado da última verificação (`scripts/check.py`, emulador do Studio)

| Métrica | Antes da Fase 0 | Agora |
|---|---|---|
| RAM livre (de 28.672 B, contando o BSS) | 5.516 B | 8.308 B |
| Assets no Studio (de 128) | 127 | 77 |
| Pior quadro (de 33,3 ms) | 33,3 ms | 29,0 ms |
| PPU, pior caso | 29,5 ms | 24,9 ms |
| Instruções por quadro, pior caso | 83 mil | 69 mil |

- 4 pistas, 3 voltas com pit (piloto automático): 30 FPS, nenhum quadro lento.
- 7 cenas fixas: 0 pixel diferente em relação a antes da Fase 0.
- Compilação e conversão de assets do Studio idênticas às do `dist/`.
- SDK (`console.h`, `riscplay_audio.*`, `linker.ld`, `startup.S`) sem alterações em relação à linha de base.
- Build nativo Linux compila (não foi executado depois da Fase 0).
- `dist/topgear.html` abriu e correu no Chrome headless a ~30 FPS.
- A meta do plano de "≤ 58 mil instruções" não foi atingida. Ela partia de um limite estimado errado; a métrica adotada é o tempo ocupado do quadro.

## O que a Fase 0 mudou
- **Atlas:** `assets/atlas.json` + `scripts/gen_atlas.py` juntam 68 sprites em 16 imagens e geram `src/atlas.h` com os mesmos nomes de macro. Os PNGs individuais continuam sendo as fontes.
- **Fonte:** `scripts/gen_font.py`, `font_a.png`, `font_b.png` e `draw_text()` em `src/render.c`. Testada temporariamente; nenhuma tela a usa ainda.
- **RAM e CPU:** dados por linha reduzidos em `render.c`, comando de PPU inline (`ppu_span`), atalho na amostragem da curva (`track.c/.h`) e linhas largas agrupadas por material.
- **`src/udiv64.c`:** `__udivdi3` de 224 B no lugar da de 1.816 B. Sem divergência em 19,6 milhões de casos no PC, incluindo o domínio do áudio. O som não foi conferido de ouvido.
- **Gate:** `scripts/check.py` (novo); `scripts/build.py` agora mostra a RAM total e gera os atlas.
- **Outros:** `native/build_native.py` passou a copiar `atlas.h`. `AGENTS.md`, `README.md` e `PLANO_DE_MELHORIAS.md` foram atualizados.

## Git e ambiente
- Branch de trabalho: `melhorias`. A Fase 0 está no commit `v0`.
- `riscplay-studio/` é uma cópia local no `.gitignore` (não commitar); `build.py` e `check.py` usam essa cópia.
- Ambiente atual: Arch, `riscv64-elf-gcc` 16.2.0, Pillow 13, Google Chrome. Gate OK após o Sprint 1 (RAM 24.160 B, 4.512 livres, pior quadro 29,5 ms).
- Acordado: Sprint 1 e parar para perguntar; pit abastece andando; um commit por item, sem push.

## Pendências
1. Testar `dist/topgear.json.prog` na **FPGA real**: FPS, linhas espelhadas da pista, atlas, cores e áudio. O tempo de PPU do emulador é aproximado.
2. Jogar de verdade (balanceamento do tanque, entrada no pit no teclado, som na pausa): só houve piloto automático e testes.

## Para retomar
```bash
python3 scripts/build.py     # gera dist/
python3 scripts/check.py     # gate completo
```
- Cenas de referência do fim do Sprint 1: `~/.cache/topgear-dev/sprint1/pause` (fora do repositório).
- Testes de lógica: `python3 scripts/test_logic.py`.
