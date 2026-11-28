# Próximos Passos — Top Gear (Riscplay DRV32)

Roadmap técnico ordenado por **impacto em jogabilidade**, mantendo como requisito absoluto a **execução 100% compatível no Riscplay (DRV32 / RV32I)**.

---

## Regra #0 — Garantia de Execução no Riscplay (obrigatória em toda etapa)

| Restrição | Limite DRV32 | Situação atual | Margem disponível |
|---|---|---|---|
| Firmware (código + dados + BSS) | `28.672 bytes` (`0x7000`, 4 KiB pilha) | `18.452 bytes` | **~10,2 KiB livres** |
| Arquitetura da CPU | **RV32I / ILP32** (sem extensão M) | 100% compatível | Evitar `/` e `%` em loops por quadro |
| Quantidade de sprites | Até `128` assets no Studio | `99` sprites | **29 slots livres** |
| SDRAM | `0x200000` palavras (32 bits) | ~`0x112000` | Ampla folga |
| Compatibilidade Studio / FPGA | Compilar via `server.py` (`dirty: false`) | Validado | Manter `console.h` só em `src/render.c` |
| Desempenho PPU | ≥ 30 FPS estáveis | `30 FPS` | Agrupar paletas e evitar overdraw |

> **Gate obrigatório após cada item concluído:**
> 1. `python3 scripts/build.py` (firmware `< 28.672 bytes`, sprites `<= 128`, zero erros).
> 2. Validar compilação byte-a-byte com o `server.py` do Riscplay Studio (`dirty: false`).
> 3. Validar execução no emulador DRV32 (`core.js`, `fault == null`, FPS estável).
> 4. Testar os entregáveis de navegador (`dist/topgear.html`, `dist/topgear.riscplay.json`, `dist/topgear.json.prog`).
> 5. Recompilar o executável nativo local (`python3 native/build_native.py`) sem alterar `src/` para o Linux.

---

## Backlog Ordenado por Impacto em Jogabilidade

### Prioridade 1 — Pista lateral de Pit Stop (apenas gasolina) funcional para Jogador e IA *(Core)*
- **Impacto:** Altíssimo — cria estratégia real de corrida (gerenciamento de combustível + disputa de parada com a IA).
- **Custo estimado DRV32:** ~1,2 KiB RAM · 0 sprites novos · baixo custo PPU.
- **Escopo:**
  - Rampa de entrada e saída suave no lado direito entre `PIT_START_U` e `PIT_END_U`, com divisória/mureta e `PIT_WALL`/`PIT_LANE` alinhados.
  - **Jogador:** ao entrar na via lateral (`player_x > 118`), ativa limitador de velocidade (`<= 140`) e abastece **somente gasolina** (`g.fuel -> 1000`, sem recarregar nitro), com aviso piscante de `PIT` na reserva.
  - **IA (`Rival`):** adicionar `fuel` e `pit_state` (`NONE`, `ENTERING`, `REFUELING`, `EXITING`); rivais consomem combustível, entram no pit quando `fuel < 260`, abastecem até `>= 960`, retornam à pista e perdem velocidade se ficarem sem combustível fora do pit.
- **Arquivos:** `src/game.h`, `src/track.h/.c`, `src/physics.c`, `src/render.c`.

### Prioridade 2 — Menu inicial completo (pista, voltas, oponentes, carro e câmbio) *(Core)*
- **Impacto:** Altíssimo — dá controle total da configuração da corrida antes da largada.
- **Custo estimado DRV32:** ~0,9 KiB RAM · 0–2 sprites novos · custo PPU nulo na corrida.
- **Escopo:**
  - Navegação vertical (`↑`/`↓`) entre 5 campos e ajuste (`←`/`→`): **Carro** (`0..3` com barras de atributos), **Pista** (`1..4` com bandeira), **Número de voltas** (`1..5`), **Número de oponentes** (`1..5`, reutilizando cores se > 3) e **Câmbio** (`AUTO`/`MANUAL`).
  - Substituir constantes fixas `TOTAL_LAPS` e `NUM_RIVALS` por `g.total_laps` e `g.num_rivals`.
- **Arquivos:** `src/game.h`, `src/physics.c`, `src/render.c`.

### Prioridade 3 — Colisão com objetos fora da pista (árvores, placas e mureta do pit)
- **Impacto:** Alto — elimina o "corte de curva pela grama" e dá peso real ao controle do carro.
- **Custo estimado DRV32:** ~0,4 KiB RAM · 0 sprites novos · custo PPU nulo.
- **Escopo:**
  - Checar proximidade do jogador com os props ancorados em `Z` (`k << 6`) quando `|g.player_x|` excede a largura da pista (exceto dentro da baia livre do pit).
  - Aplicar desaceleração forte, pequeno recuo para a pista, cooldown de colisão e efeito sonoro de impacto.
- **Arquivos:** `src/physics.c`, `src/track.h/.c`.

### Prioridade 4 — Mini mapa no canto superior com posições coloridas *(Core)*
- **Impacto:** Alto — leitura tática imediata da pista, distância para rivais e paradas de pit da IA.
- **Custo estimado DRV32:** ~0,8 KiB RAM · 8 sprites pequenos (`48×36` por pista + 4 pontos `4×4`) · apenas `1 + N` sprites extras por quadro na PPU.
- **Escopo:**
  - Mini mapa no canto superior esquerdo (`x = 4, y = 24`, abaixo do HUD e oposto ao contador de FPS).
  - Traçado pré-renderizado por país + tabela `TRACK_MAP_XY[4][32][2]` em `src/track.c` (zero trigonometria em runtime).
  - Pontos coloridos (`red`, `white`, `purple`, `blue`) para cada oponente e marcador destacado/piscante para o jogador.
- **Arquivos:** `assets/sprites/`, `assets/manifest.json`, `src/track.h/.c`, `src/render.c`.

### Prioridade 5 — Tela final de Leaderboard (Restart / Voltar ao Menu) + Melhor Volta *(Core)*
- **Impacto:** Alto — fecha o ciclo da corrida com classificação clara e rejogabilidade imediata.
- **Custo estimado DRV32:** ~1,0 KiB RAM · 2 labels pequenos (`lbl_restart`, `lbl_menu`) · sem impacto durante a corrida.
- **Escopo:**
  - Registrar tempo de chegada real de cada competidor (e estimar os que ainda não cruzaram ao fim da corrida), ordenando o ranking completo (`1º..Nº`).
  - Exibir posição, cor do carro (destacando o jogador), tempo total e **Melhor Volta (*Best Lap*)**.
  - Menu final navegável com duas ações confirmadas por `X`: **RESTART** (mantém configurações da corrida) e **MENU** (volta à tela título).
- **Arquivos:** `src/game.h`, `src/physics.c`, `src/render.c`, `assets/sprites/`.

### Prioridade 6 — Morros reais com projeção vertical em `Z` e oclusão de crista
- **Impacto:** Alto — muda o ritmo de frenagem e visibilidade de curvas/rivais além do topo, elevando muito o nível de Computação Gráfica.
- **Custo estimado DRV32:** ~0,9 KiB RAM · 0 sprites novos · custo PPU igual ou menor (faixas oclusas não são desenhadas).
- **Escopo:**
  - Integrar `world_y` por faixa `Z` (análogo ao `world_x` das curvas) e manter `max_y_clip` de baixo para cima para ocultar trechos da estrada, props e rivais que estiverem atrás de uma crista.
- **Arquivos:** `src/render.c`, `src/track.c`.

### Prioridade 7 — Placas direcionais de curva (`←` / `→`) e aviso antecipado de Pit Stop
- **Impacto:** Médio-Alto — leitura muito mais intuitiva de curvas fechadas e entrada no pit em alta velocidade.
- **Custo estimado DRV32:** ~0,3 KiB RAM · 2–4 sprites pequenos (reutilizando `invert_render_x` da PPU para espelhar `←`/`→`!).
- **Escopo:**
  - Usar `invert_render_x = 1` da própria PPU do Riscplay para apontar a seta da placa no sentido exato da curva.
  - Exibir placa de aviso `PIT` à direita ~200 unidades antes de `PIT_START_U`.
- **Arquivos:** `assets/sprites/`, `src/render.c`.

### Prioridade 8 — Vácuo (*Slipstream / Drafting*)
- **Impacto:** Médio-Alto — recompensa alinhar atrás dos rivais nas retas para ganhar embalo e ultrapassar.
- **Custo estimado DRV32:** ~0,2 KiB RAM · 0 sprites novos · custo PPU nulo.
- **Escopo:**
  - Quando o jogador estiver atrás de um rival (`dz` entre `60` e `260` unidades e `|dx| < 26`), conceder ganho gradual de velocidade máxima (`+25` a `+40`) e leve efeito sonoro/balão ocasional.
- **Arquivos:** `src/physics.c`.

### Prioridade 9 — Câmbio manual mais recompensador (*Shift Light* + bônus)
- **Impacto:** Médio — faz o modo `MANUAL` oferecer vantagem real de performance em relação ao `AUTO`.
- **Custo estimado DRV32:** ~0,2 KiB RAM · 0 sprites novos · custo PPU mínimo.
- **Escopo:**
  - Piscar a barra vermelha de RPM quando a marcha atual atingir a faixa ideal de troca; pequeno bônus de aceleração (`+1`) no modo manual quando dentro da faixa ótima.
- **Arquivos:** `src/physics.c`, `src/render.c`.

### Prioridade 10 — Pausa durante a corrida (`Continuar` / `Reiniciar` / `Menu`)
- **Impacto:** Médio — essencial para partidas com mais voltas e testes.
- **Custo estimado DRV32:** ~0,4 KiB RAM · 0 sprites novos.
- **Escopo:**
  - Atalho dedicado (ex.: `L2`) abre overlay de pausa congelando física, relógio de corrida e música, com opções `Continuar`, `Reiniciar` e `Menu`.
- **Arquivos:** `src/game.h`, `src/physics.c`, `src/render.c`, `src/main.c`.

### Prioridade 11 — Modo Campeonato (4 pistas em sequência com pontuação)
- **Impacto:** Médio — adiciona progressão completa no estilo Top Gear clássico (EUA → Brasil → Japão → Itália).
- **Custo estimado DRV32:** ~0,7 KiB RAM · 0 sprites novos.
- **Escopo:**
  - Opção no menu (`CORRIDA ÚNICA` vs `CAMPEONATO`), tabela de pontos por colocação (`10, 6, 4, 2`) acumulada entre as 4 etapas e pódio final após a Itália.
- **Arquivos:** `src/game.h`, `src/physics.c`, `src/render.c`.

### Prioridade 12 — Identidade visual por pista (cores de terreno por país)
- **Impacto:** Médio-Baixo (visual/imersão) — deixa cada país imediatamente reconhecível.
- **Custo estimado DRV32:** ~0,3 KiB RAM · 6 sprites pequenos (`127×4` para areia/noite/campo) · 0 custo extra de PPU por quadro.
- **Escopo:**
  - Paletas de terreno dedicadas: areia dourada em Las Vegas, grama tropical no Rio, acostamento escuro/noturno em Tóquio e verde-oliva em Roma.
- **Arquivos:** `assets/sprites/`, `assets/manifest.json`, `src/render.c`.

### Prioridade 13 — Áudio expandido (menu, variações por pista e alertas)
- **Impacto:** Médio-Baixo (imersão e feedback) — enriquece a experiência sem afetar FPS.
- **Custo estimado DRV32:** ~0,8 KiB RAM · 0 sprites novos · 0 custo PPU.
- **Escopo:**
  - Tema curto para o menu inicial, variações de padrão musical por pista em `src/music.h`, alerta sonoro ao entrar na reserva (`< 20%` combustível) e efeito sutil ao passar na grama/zebra.
- **Arquivos:** `src/music.h`, `src/physics.c`.

---

## Orçamento Total Estimado (todos os 13 itens juntos)
- **RAM adicional estimada:** ~`7,9 KiB` → total final estimado ~`26,3 KiB` (ainda abaixo do teto de `28.672 bytes` do DRV32, com margem de segurança; caso se aproxime de `27 KiB`, otimizar tabelas com `uint8_t`/`int8_t`).
- **Sprites adicionais estimados:** ~`18` sprites pequenos → total ~`117 / 128` sprites (dentro do limite oficial do Riscplay Studio).

---

## Sugestão de Sprints
- **Sprint 1 (Core jogável completo):** Prioridades **1, 2, 4 e 5** (Pit Stop + IA, Menu completo, Mini mapa, Leaderboard com Restart/Menu) + Gate Riscplay.
- **Sprint 2 (Física e CG de destaque):** Prioridades **3, 6, 7 e 8** (Colisão lateral, Morros reais com oclusão em `Z`, Placas direcionais/Pit, Vácuo) + Gate Riscplay.
- **Sprint 3 (Polimento e progressão):** Prioridades **9, 10, 11, 12 e 13** (Shift light, Pausa, Campeonato, Terrenos por país, Áudio expandido) + Gate Riscplay final.
