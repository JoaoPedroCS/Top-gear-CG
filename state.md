# Estado do trabalho — 27/11/2026

## Onde parou
- **Fase 0** do `PLANO_DE_MELHORIAS.md`: concluída (commit `v0`).
- **Sprint 1 da Fase 1: concluído** (menu, pit, resultado, pausa). Detalhes e orçamento no `PLANO_DE_MELHORIAS.md`.
- Depois do Sprint 1, duas correções:
  - `dist/topgear.html` não era regenerado (o build procurava o Studio em `~/Downloads`). O `check.py` agora falha se o HTML estiver desatualizado.
  - Linux nativo: a música não voltava depois da pausa, porque `riscplay_audio_all_off()` em `native/audio_native.c` descartava a música.
- **Próximo passo:** o usuário escolhe o caminho (ainda sem resposta):
  1. Visual: detalhes e névoa na pista, depois morros reais (recomendado se a avaliação for de Computação Gráfica).
  2. Pilotagem (Sprint 2): inércia, IA, vácuo, colisões com o cenário e superfícies.
  3. Liberar RAM primeiro.
- **Orçamento:** 4.512 B livres (~4,0 KiB descontada a margem de 500 B). Minimapa, Fase 2 e Fase 3 (~4,3 KiB estimados) não cabem todos; a Fase 4 não cabe sem liberar RAM.

## Forma de trabalho pedida
- Executar por etapas e perguntar **antes de começar a próxima**.
- Durante uma tarefa, **não fazer perguntas**: decidir, registrar e relatar no fim.
- Um commit por item na `melhorias`, **sem push**.
- Pit: o carro abastece andando na via lateral.

## Última verificação (`scripts/check.py`, emulador do Studio)

| Métrica | Antes da Fase 0 | Fim da Fase 0 | Depois do Sprint 1 |
|---|---|---|---|
| RAM livre (de 28.672 B, contando o BSS) | 5.516 B | 8.368 B | **4.512 B** |
| Assets no Studio (de 128) | 127 | 77 | 77 |
| Pior quadro (de 33,3 ms) | 33,3 ms | 28,8 ms | **29,5 ms** |

- 4 pistas, 3 voltas, **5 rivais**, com pit, pausa e tela de resultado (piloto automático): nenhum quadro abaixo de 30 FPS.
- Compilação e conversão de assets do Studio idênticas às do `dist/`.
- SDK (`console.h`, `riscplay_audio.*`, `linker.ld`, `startup.S`) sem alterações.
- `scripts/test_logic.py`: 147 verificações de lógica e o teste do áudio nativo, sem falhas. O alerta de deslocamento de número negativo em `track.c` (código anterior ao Sprint 1) está desativado.
- `dist/topgear.html`: abriu no Chrome headless na tela do novo menu.
- `dist/topgear-linux`: recompilado; ficou 5 s aberto até o tempo limite encerrá-lo. Telas e som não foram conferidos.
- A revisão do código foi só do próprio autor, sem segundo revisor.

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
