# Objetivo: HUD no estilo do Top Gear 2

## O que foi pedido
Deixar a interface da corrida parecida com a do **Top Gear 2** (SNES), com:

1. **Minimapa** da pista.
2. **Velocímetro** (o "acelerômetro") como o do jogo de referência.
3. **Voltas** e **combustível** mostrados numa interface como a da referência, de preferência no lugar da atual.

O objetivo é a interface da imagem de referência, **não** copiar o Top Gear 2 inteiro.

## Referência
Descrição da captura de tela enviada (a imagem não está no repositório). Não há barra de fundo no topo: os elementos ficam direto sobre o céu e o cenário.

| Posição | Elementos |
|---|---|
| Alto, à esquerda | barras do velocímetro, crescentes, de verde a vermelho; abaixo, a velocidade em número grande (`112 MPH`) |
| Abaixo do velocímetro | `AUTO` e a fileira de marchas `R 1 2 3 4 5 6`, com a atual destacada; ícone do carro; barra de combustível horizontal de `E` a `F` |
| Alto, à direita | tempo de corrida (`0'58"81`) |
| Abaixo do tempo | minimapa com o traçado da pista e marcadores de posição (`1UP`, `1ST`) |
| Abaixo do minimapa | `LAP 1/3` e a colocação (`4TH`) |

## Situação atual
- O topo tem uma barra escura com posição, volta, velocidade, marcha, nitro e uma barra de velocidade.
- O combustível é um medidor vertical na borda direita, com o aviso `BOX!`.
- Não há minimapa.

## Proposta (ainda **não aprovada**)
- Remover a barra escura e seguir a disposição da referência.
- Manter **KMH** e os textos em **português** (`VOLTA 1/3`, `4º`), com marchas de 1 a 5, como no jogo atual.
- Manter o contador de nitro, o aviso `BOX!` e o contador de FPS.
- Deixar de fora o ícone do carro: ele parece indicar dano, que o jogo não tem.
- Minimapa, três opções:
  1. **Um mapa por pista (recomendada):** um script gera um traçado fechado, inspirado nas curvas da pista, salvo como imagem. Os pontos do jogador e dos rivais usam uma pequena tabela de posições (cerca de 128 bytes com 16 pontos por pista). O desenho não reproduz exatamente cada curva.
  2. **Um traçado único:** gasta menos memória, mas as 4 pistas ficam iguais.
  3. **Barra de progresso:** a mais simples, mas não é um minimapa.

## Limites
Medidos em 28/11/2026:

| Recurso | Uso |
|---|---|
| RAM de programa | 28.444 de 28.672 bytes (**228 livres**) |
| Imagens (assets) | 113 de 128 (**15 livres**) |
| Quadro mais lento no `check.py` | 32,8 de 33,3 ms (4 pistas a cerca de 30 FPS) |

- Substituir o HUD atual deve liberar parte da memória, mas ainda não se sabe se tudo cabe.
- Remover a barra do topo deve compensar parte do custo de desenho; falta medir.
- Valem as regras do `AGENTS.md`; `python3 scripts/check.py` precisa continuar passando.

## Pendente
Aprovar a disposição e escolher a opção de minimapa. Nenhum código do jogo foi alterado.
