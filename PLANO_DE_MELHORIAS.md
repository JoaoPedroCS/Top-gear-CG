# Plano de Melhorias — Top Gear (Riscplay DRV32)

Objetivo: uma experiência **mais moderna e realista**, sem nunca deixar de rodar no Riscplay.

Este plano complementa o `PROXIMOS_PASSOS.md`. Os 13 itens de lá continuam valendo, mas o orçamento mudou e a ordem foi revista.

---

## 1. Situação real hoje

| Recurso | Limite | Em uso | Livre | O `PROXIMOS_PASSOS.md` dizia |
|---|---|---|---|---|
| RAM (código + constantes + dados + BSS) | 28.672 B | **23.156 B** | **5.516 B** | ~10,2 KiB livres |
| Assets no Studio | 128 | **127** | **1** | 29 livres |
| SDRAM (área de assets, a partir de `0x100000`) | 1.048.576 palavras | 82.350 | folga ampla | folga ampla |
| CPU por quadro (30 FPS) | ~70 mil instr. (aprox.) | 54–70 mil | **quase zero nos piores trechos** | não medido |
| PPU por quadro (30 FPS) | 33 ms | 19–21 ms | ~12 ms | não medido |

Observações:

- O `build.py` mostra `20.520 bytes`, mas esse é só o `.bin`. O **BSS (2.636 B)** também ocupa RAM, e o `linker.ld` o conta no limite.
- CPU e PPU foram medidas **apenas no emulador** (o `riscplay-studio/dist/core.js`, cujo tempo de PPU é declaradamente aproximado), nas pistas USA e Brasil. **Japão, Itália e a FPGA real ainda não foram testados.**
- Os 13 itens antigos somam ~7,9 KiB estimados e ~18 sprites. **Não cabem** sem a Fase 0.
- A CPU não lê a SDRAM (só a PPU). Tabelas e dados do jogo precisam ficar nos 32 KiB.

---

## 2. Regras que não podem ser quebradas

Depois de **cada** item:

1. `python3 scripts/build.py` sem erros.
2. `_ebss - 0x80000000 <= 28.672` (o linker barra; o `build.py` passa a **mostrar** esse número).
3. No máximo 128 assets, cada um com no máximo 127×127.
4. Compilar pelo `server.py` do Studio e obter firmware **idêntico** ao de `dist/`.
5. Converter os assets pelo Studio sem erro, com os **mesmos endereços** do `build.py` (só a ausência de erro foi verificada até hoje).
6. No emulador: `fault == null` e **30 FPS** nas 4 pistas, na largada, em curva fechada, no pit e com todos os rivais visíveis.
7. SDK intocado (`console.h`, `riscplay_audio.*`, `linker.ld`, `startup.S`); `console.h` incluído só em `render.c`.
8. Profundidade preservada: `player_z` é a posição real do carro. Desenho, ranking, voltas e colisões usam o mesmo `Z`.

**Se um item estourar o orçamento, ele é simplificado ou descartado.** O jogo estável tem prioridade.

---

## 3. Fase 0 — Abrir espaço (obrigatória antes de qualquer novidade)

Os ganhos abaixo são **estimativas** até serem medidos.

### 0.1 Linha de base
- Fazer commit do estado atual (hoje `src/`, `assets/` e `scripts/` não estão no Git).
- Testar na FPGA, ou pedir o teste a quem tiver acesso: FPS, sprites espelhados (a pista usa `invert_render_x` com 1 linha de altura), cores e áudio.
- Criar `scripts/check.py` para automatizar o gate: RAM total, contagem de sprites, compilação do Studio, e FPS/instruções nas 4 pistas.

### 0.2 Atlas de sprites (de 127 para ~90 assets)
Vários desenhos são empilhados num mesmo PNG. Cada um é acessado por `ADDR + índice × altura × (largura / 4)`. Para isso, a largura precisa ser múltipla de 4, completando com transparência. A tabela `roadline` já usa essa técnica.

| Atlas | Substitui | Slots recuperados |
|---|---|---|
| Fonte A–Z e 0–9 (célula 8×9, 3 PNGs) | 10 dígitos + 8 rótulos | ~15 |
| Tamanhos pequenos dos carros (1 por carro) | 4 PNGs por carro | ~12 |
| Bandeiras | 4 | 3 |
| Árvores e placas pequenas | 4 + 3 | ~5 |
| Nitro e fumaça | 2 + 2 | 2 |

A fonte é o maior ganho: com ela, **qualquer texto** (menu, pausa, ranking, tempos) sai sem criar sprite novo. Os offsets devem ser calculados no `render.c` a partir da macro base, porque o Studio gera o `generated_assets.h` por imagem.

### 0.3 RAM (meta: pelo menos 7,5 KiB livres)
- **Vetores por linha do `render.c`:** reduzir os duplicados (`L_*`, `G_*`, `ROW_*`). Estimativa: 500–900 B.
- **Experimento com `__udivdi3`:** ocupa **1.816 B** e é chamada uma vez, por `riscplay_audio_update_ms` (SDK). Dá para testar uma versão menor definida em um arquivo próprio, sem alterar o SDK. Ela precisa dar resultados idênticos para todos os operandos que o áudio usa. **Se houver qualquer dúvida, manter a original.**
- Tabelas novas em `int8_t`/`uint8_t`.

### 0.4 CPU (meta: pior caso até 58 mil instruções)
No perfil medido, `render_frame` usa ~49%, `mul_small` ~15%, `__render_sprite` ~12% e a amostragem da pista ~9%.
- Calcular a curva a cada 2 linhas na parte próxima da tela e interpolar, mantendo 1 linha de resolução.
- Montar no próprio `render.c` o comando da PPU para linhas de 1 px, reaproveitando os campos constantes.
- Calcular a integração da curva por diferenças, com menos multiplicações.

Como há sincronismo vertical, passar do orçamento **derruba o FPS em degraus** (30 → 20). Por isso a folga é essencial.

**Critério de saída:** ≥ 7,5 KiB de RAM livres, ≥ 30 slots de assets, pior caso ≤ 58 mil instruções e visual igual ao atual.

---

### Resultado da Fase 0 ✅ (concluída em 27/11/2026)

| Métrica (emulador, 4 pistas, 3 voltas com pit) | Antes | Depois |
|---|---|---|
| RAM usada / livre | 23.156 / 5.516 B | **20.364 / 8.308 B** |
| Assets no Studio (livres) | 127 (1) | **77 (51)** |
| Pior quadro, dos 33,3 ms disponíveis | 33,3 ms | **29,0 ms** |
| Quadro mediano | ~24 ms | ~23 ms |
| Instruções por quadro (pior) | 83 mil | 69 mil |
| PPU (pior) | 29,5 ms | 24,9 ms |
| Diferença visual em 7 cenas fixas | — | **0 pixel** |

- A meta de "pior caso ≤ 58 mil instruções" partia de um limite estimado errado (~70 mil): quadros com 83 mil quase sempre cabiam em 30 FPS. A métrica correta é o **tempo ocupado do quadro**, medido pelo `check.py`. A folga no pior caso é de **~4,3 ms (13%)**.
- `__udivdi3`: 1.816 → 224 B, sem divergência em 19,6 milhões de casos, incluindo todos os operandos que o áudio pode gerar.
- **Pendente:** teste na FPGA real.
- Revalidado com `riscv64-elf-gcc` 16.2.0 e o Studio local em `riscplay-studio/`: RAM 20.304 B (8.368 livres), 77 assets, pior quadro 28,8 ms.

---

## 4. Fase 1 — Corrida completa (core)

| # | Item | O que entrega | RAM est. | Atenção |
|---|---|---|---|---|
| 1.1 | **Menu completo** | Carro, pista, voltas (1–5), oponentes (1–5), câmbio | 0,9 KiB | Usa a fonte. Testar 5 rivais no pior caso de CPU |
| 1.2 | **Pit stop do jogador e da IA** | Via lateral com entrada e saída, limitador, só gasolina, IA com combustível | 1,2 KiB | A mureta precisa respeitar o `Z` real |
| 1.3 | **Resultado e melhor volta** | Classificação completa, tempos, Reiniciar/Menu | 0,8 KiB | Estimar o tempo de quem não terminou |
| 1.4 | **Pausa** | Continuar, Reiniciar, Menu | 0,3 KiB | Congelar física, relógio e música; o passo fixo não pode "recuperar" a pausa |
| 1.5 | **Minimapa** | Posições coloridas | 0,7 KiB | Pontos em um atlas |

Subtotal: **~3,9 KiB**.

---

### Resultado do Sprint 1 ✅ (itens 1.1 a 1.4)

| Métrica (emulador, 4 pistas, 3 voltas, **5 rivais**, pit, pausa e resultado) | Antes | Depois |
|---|---|---|
| RAM usada / livre | 20.304 / 8.368 B | **24.160 / 4.512 B** |
| Assets no Studio | 77 | 77 |
| Pior quadro (de 33,3 ms) | 28,8 ms | **29,5 ms**, sem quadros lentos |

- Custo real: menu ~0,84 KiB, pit ~0,93 KiB, resultado ~1,37 KiB, pausa ~0,64 KiB, total **~3,8 KiB** (estimativa do plano: 3,2 KiB).
- Balanceamento: o tanque passou a durar ~2 voltas (antes ~4, e o pit nunca era necessário em 3 voltas).
- A mureta é a própria zebra direita, sem comandos extras de PPU. Uma mureta desenhada à parte levava o pior quadro a 32,6 ms.
- **Reavaliar o orçamento:** restam 4,5 KiB (~4,0 KiB descontada a margem de 500 B). Minimapa (1.5, ~0,7) + Fase 2 (~2,0) + Fase 3 (~1,6) = ~4,3 KiB **não cabem** pelas estimativas, que ficaram ~19% abaixo no Sprint 1. A Fase 4 não cabe sem liberar RAM.
- **Pendente:** teste na FPGA real e teste jogando (teclado/controle).

---

## 5. Fase 2 — Realismo de pilotagem

Roda a 30 Hz, fora do desenho: custo baixo de CPU e nenhum de PPU. É onde há **mais realismo por byte**.

| # | Item | Comportamento | RAM est. |
|---|---|---|---|
| 2.1 | **Inércia lateral** | O carro ganha velocidade lateral. Em excesso na curva, a traseira escorrega (fumaça e som) e é preciso corrigir | 0,3 KiB |
| 2.2 | **Transferência de peso** | Frear antes da curva aumenta a aderência; acelerar forte em curva reduz | 0,1 KiB |
| 2.3 | **IA com personalidade** | Freia antes das curvas, busca a tangência, ultrapassa e defende, e erra de vez em quando | 0,6 KiB |
| 2.4 | **Vácuo** | Alinhar atrás de um rival aumenta a velocidade máxima | 0,2 KiB |
| 2.5 | **Colisão com o cenário** | Árvores, placas e mureta do pit | 0,4 KiB |
| 2.6 | **Superfícies** | Asfalto, zebra (vibração) e grama (menos aderência) | 0,2 KiB |
| 2.7 | **Câmbio manual com recompensa** | Luz de troca e bônus na faixa ideal | 0,2 KiB |

Subtotal: **~2,0 KiB**.

Requisito: manter uma opção **Arcade** (padrão, como hoje) e uma **Simulação**, se couber, para o realismo não tornar o jogo frustrante no teclado.

---

## 6. Fase 3 — Visual moderno

### 3.1 Detalhes "de graça" gravados na tabela da pista
Cada linha do `roadline_*.png` corresponde a uma largura de pista e, portanto, a uma **distância**. O que for pintado nela **não gasta CPU, RAM nem comandos extras de PPU**:

- textura e granulado no asfalto;
- marcas de pneu na trajetória;
- linhas de borda e faixas múltiplas;
- zebra com sombra;
- **névoa de profundidade**, com cores que clareiam perto do horizonte.

Cuidados: no máximo 255 cores por imagem, e a grama fora dos ±124 px precisa acompanhar a névoa (algumas faixas sólidas em um atlas). **É o primeiro item visual a fazer.**

### 3.2 Morros reais com crista
- O renderer atual (1 linha de tela = 1 trecho de pista) facilita o item: somar a altura a cada linha, ocultar o que fica atrás da crista e preencher os vãos nas descidas.
- Rivais e props atrás da crista são cortados **de baixo para cima**: basta copiar `largura × linhas visíveis`.
- A linha do jogador continua fixa (`CAR_ROW_Y`), preservando a correção de profundidade.
- Morros passam a afetar a velocidade (subida freia, descida acelera).
- Custo estimado: 0,9 KiB. É o **maior risco de CPU** do plano; fazer em um branch separado.

### 3.3 Itens visuais menores

| Item | Como | Custo |
|---|---|---|
| Céu em degradê, entardecer, noite | Faixas sólidas sobre o fundo | ~0,2 KiB, poucos comandos |
| Identidade por país (areia, tropical, noite, oliva) | **Cada terreno exige um par próprio de `roadline`** e cores de grama | ~6 PNGs de pista + 1 atlas, ~0,2 KiB |
| Placas de curva `←` `→` | Um sprite, espelhado pela PPU | 1 asset |
| Placa de aviso do pit | Antes de `PIT_START_U` | 1 asset |
| Pórtico de largada com semáforo | Prop ancorado no `Z` da linha de chegada | 1–2 assets |
| Luzes de freio nos carros | Sprite pequeno sobre a traseira | 1 asset |
| Tremor em batida e zebra | Deslocar o carro 1–2 px | desprezível |
| Chuva (opcional) | Poucos sprites + menos aderência | **medir a PPU antes** |

A identidade por país custa mais do que o previsto no roadmap antigo, porque agora a grama próxima da pista faz parte da imagem `roadline`.

Subtotal da Fase 3: **~1,6 KiB** (estimativa).

---

## 7. Fase 4 — Imersão e rejogabilidade

| Item | Detalhe | RAM est. |
|---|---|---|
| Parciais e diferença para o líder | `+1.2s` no HUD | 0,2 KiB |
| Carro fantasma | Amostra a melhor volta e a reproduz durante a mesma sessão | 0,6 KiB |
| Campeonato | 4 pistas, pontos e pódio | 0,7 KiB |
| Dificuldade | Fácil, Normal, Difícil | 0,1 KiB |
| Alertas sonoros | Reserva, última volta, melhor volta, zebra | 0,3 KiB |
| Música no menu e por pista | Padrões curtos, reaproveitados | 0,5 KiB |
| Som de motor por RPM (**experimento**) | Divide canais com a música e os efeitos; fazer um protótipo antes de decidir. Pode virar opção "motor ou música" | a medir |

Não há armazenamento persistente identificado no `console.h`. Por isso, recordes e fantasma valem **só até reiniciar o console**.

---

## 8. Orçamento e cortes

| Bloco | RAM estimada |
|---|---|
| Fase 1 | ~3,9 KiB |
| Fase 2 | ~2,0 KiB |
| Fase 3 | ~1,6 KiB |
| Fase 4 (sem o motor) | ~2,4 KiB |
| **Total** | **~9,9 KiB** |
| Disponível após a Fase 0 (**medido**) | **8,1 KiB** (8.308 B) |

**Nem tudo cabe.** Descontada a margem, sobram ~7,6 KiB: as Fases 1 a 3 (~7,5 KiB) ficam no limite. A Fase 4 só entra com o que sobrar. Medir a RAM real após cada item e reavaliar.

Reservar sempre **500 B de margem**, além dos 4 KiB de pilha que o linker já separa.

**Ordem de corte, se faltar espaço:** motor por RPM → fantasma → campeonato → música por pista → chuva → modo Simulação → minimapa detalhado (trocar por uma barra de progresso).

---

## 9. Ordem recomendada

1. **Fase 0** (linha de base, atlas, RAM, CPU).
2. **Sprint 1 — jogo completo:** menu, pit, resultado, pausa.
3. **Sprint 2 — sensação de pilotagem:** inércia, IA, vácuo, colisões, superfícies.
4. **Sprint 3 — salto visual:** detalhes e névoa na pista, minimapa, placas, céu.
5. **Sprint 4 — morros reais**, em branch separado; só entra se mantiver 30 FPS.
6. **Sprint 5 — extras**, conforme o orçamento.

Se o prazo for curto e a entrega for avaliada em Computação Gráfica, antecipar **3.1** e **3.2** logo após a Fase 0: são os itens que mais mostram técnica gráfica (perspectiva, profundidade e oclusão).

---

## 10. Principais riscos

| Risco | Mitigação |
|---|---|
| A FPGA se comporta diferente do emulador | Testar já na Fase 0 e ao fim de cada sprint |
| FPS cai de 30 para 20 | Medir o pior caso a cada item; manter folga de CPU |
| RAM estoura | Mostrar o `_ebss` no build; seguir a ordem de corte |
| O atlas quebra no Studio | Converter um atlas pequeno primeiro e comparar os endereços |
| O `__udivdi3` próprio quebra o áudio | Comparar os resultados com os da libgcc; reverter na dúvida |
| O realismo torna o jogo difícil demais | Arcade como padrão; testar no teclado e no controle |
