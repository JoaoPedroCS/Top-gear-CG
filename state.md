# Estado do trabalho — pausado em 27/11/2026

## Onde parou
- **Fase 0** do `PLANO_DE_MELHORIAS.md`: implementada e aprovada no emulador. Faltam o teste na FPGA e o commit.
- **Fase 1: não iniciada** (o usuário pediu para parar). Nenhum código dela foi escrito.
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

## Git
- Branch atual: `melhorias` (criada a partir de `main`). **Nenhum commit novo.** Nada foi enviado ao remoto.
- O Git não tem autor configurado, e ele não foi configurado pelo assistente.
- **Índice (staging):** contém a linha de base, de antes da Fase 0. As mudanças da Fase 0 estão fora do índice (modificadas ou não rastreadas).
- `dist/` não está rastreado.
- Refs de restauração (apontam para árvores, não para commits):
  - `refs/backup/linha-de-base`: estado antes da Fase 0.
  - `refs/backup/indice-antes-fase0`: índice antigo, com os 109 arquivos de `topgear_riscplay_v2/` (já ausentes do disco) e o `README.md` que estava preparado.
- Ocorrido: o primeiro backup do índice falhou por falta de autor, e o `git reset` rodou mesmo assim. O índice antigo foi recuperado (110 arquivos, nenhum objeto faltando) e preso na segunda ref.

Para registrar as duas etapas separadas, fazer o primeiro commit **antes de qualquer `git add`**:

```bash
git config user.name "Seu Nome"
git config user.email "seu@email"
git commit -m "Linha de base antes da Fase 0"
git add .gitignore AGENTS.md README.md PLANO_DE_MELHORIAS.md state.md assets scripts src native
git commit -m "Fase 0: atlas, fonte, RAM/CPU e gate de verificação"
```

## Pendências
1. Testar `dist/topgear.json.prog` na **FPGA real**: FPS, linhas espelhadas da pista, atlas, cores e áudio. O tempo de PPU do emulador é aproximado.
2. Fazer os commits acima.

## Para retomar
```bash
python3 scripts/build.py     # gera dist/
python3 scripts/check.py     # gate completo
```
- As cenas de referência estão em `~/.cache/topgear-dev/fase0/ref` (fora do repositório). Comparar com `check.py --compare-scenes ~/.cache/topgear-dev/fase0/ref`. A Fase 1 muda telas de propósito, então será preciso gravar novas referências.
- **Fase 1** (se aprovada): menu completo, pit stop do jogador e da IA, resultado com melhor volta, pausa e minimapa. Estimativa de ~3,9 KiB de RAM. Medir o desempenho com 5 rivais.
