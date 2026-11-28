"""Identidade visual de cada país: chão, asfalto, névoa e céu (usado por
gen_scaled.py e gen_art.py). A ordem é a das pistas no jogo."""

# sufixo dos arquivos ("" = EUA, que mantém os nomes originais)
SUFFIXES = ("", "_bra", "_jpn", "_ita")

TERRAIN = (
    # EUA: deserto de areia
    dict(light=(216, 170, 104), dark=(200, 152, 90), shadow=(150, 108, 62),
         speck=((236, 196, 132), (176, 128, 74), (140, 122, 70)),
         fog=(226, 196, 176), road_tint=(8, 2, -8)),
    # Brasil: gramado tropical
    dict(light=(34, 164, 52), dark=(22, 136, 40), shadow=(12, 90, 28),
         speck=((70, 192, 60), (14, 112, 34), (214, 220, 60)),
         fog=(150, 200, 224), road_tint=(0, 0, 0)),
    # Japão: noite
    dict(light=(30, 78, 78), dark=(22, 62, 66), shadow=(12, 40, 46),
         speck=((52, 108, 100), (16, 48, 56), (196, 120, 200)),
         fog=(72, 58, 128), road_tint=(-22, -20, -4)),
    # Itália: campo dourado
    dict(light=(146, 164, 56), dark=(126, 144, 46), shadow=(86, 100, 32),
         speck=((178, 190, 74), (104, 122, 38), (206, 90, 52)),
         fog=(178, 172, 200), road_tint=(4, 0, -4)),
)

# céu: o topo é a cor chapada do jogo (TRACK_SKY em track.c, paleta NES);
# o degradê desce até a cor da bruma no horizonte
SKY = (
    dict(top=(0x3C, 0xBC, 0xFC), haze=(252, 222, 176), cloud=(255, 250, 238), cloud_sh=(206, 226, 246)),
    dict(top=(0x00, 0x78, 0xF8), haze=(168, 224, 252), cloud=(252, 252, 255), cloud_sh=(170, 206, 248)),
    dict(top=(0x00, 0x00, 0xBC), haze=(196, 84, 156), cloud=(110, 72, 176), cloud_sh=(72, 48, 160)),
    dict(top=(0x68, 0x88, 0xFC), haze=(252, 196, 150), cloud=(255, 232, 214), cloud_sh=(220, 180, 206)),
)


def hashed(a: int, b: int, c: int = 0) -> int:
    """Ruído determinístico (mesmo PNG a cada execução)."""
    h = (a * 374761393 + b * 668265263 + c * 2147483647) & 0xFFFFFFFF
    h = ((h ^ (h >> 13)) * 1274126177) & 0xFFFFFFFF
    return h ^ (h >> 16)
