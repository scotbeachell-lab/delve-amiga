"""Scenery for DELVE: every theme has its own set of 10 tiles, drawn here.

Order in a set (the same as SC_* in src/game.h):
    0,1  wall faces (opaque, on brick)
    2,3  props that stand on the floor and block the way
    4,5  floor details, one tile
    6-9  a floor detail of 2x2 tiles

Colours: '0'-'3' are the theme's own four scenery colours (SCENE below); 1-3 are cycled at
runtime where the theme says so, which makes water, slime, lava and runes move. The brick
and floor colours follow the theme's tint like the rest of the room.
"""
import math, random

TS = 16
SET = 10

# per theme: colours 0-3 (dark to light), cycled?
SCENE = [
    (((0x1c, 0x5c, 0x66), (0x2c, 0x96, 0x96), (0x5c, 0xc8, 0xb8), (0xf4, 0xe4, 0xb0)), 0),   # sandstone halls
    (((0x3c, 0x3c, 0x50), (0x5e, 0x5e, 0x78), (0x92, 0x92, 0xac), (0xc8, 0xc8, 0xdc)), 0),   # grey crypts
    (((0x2e, 0x4a, 0x22), (0x44, 0x70, 0x2c), (0x62, 0x98, 0x38), (0xa4, 0xcc, 0x4c)), 0),   # mossy caverns
    (((0x18, 0x40, 0x5c), (0x28, 0x78, 0xa0), (0x34, 0x8c, 0xb4), (0x5c, 0xb4, 0xd4)), 1),   # flooded vaults
    (((0x7c, 0x3c, 0x0c), (0xc8, 0x74, 0x14), (0xf8, 0xb0, 0x30), (0xff, 0xe4, 0x90)), 0),   # amber mines
    (((0x4c, 0x7c, 0xb4), (0x80, 0xb8, 0xe0), (0xa8, 0xd8, 0xf4), (0xf0, 0xfa, 0xff)), 0),   # frozen depths
    (((0x24, 0x4c, 0x10), (0x58, 0xac, 0x1c), (0x6c, 0xc4, 0x24), (0xa4, 0xec, 0x44)), 1),   # toxic sewers
    (((0x50, 0x0a, 0x16), (0x82, 0x12, 0x20), (0xb0, 0x20, 0x30), (0xdc, 0x48, 0x58)), 0),   # crimson catacombs
    (((0x4c, 0x10, 0x08), (0xd8, 0x44, 0x10), (0xff, 0x80, 0x1c), (0xff, 0xc8, 0x40)), 1),   # infernal forge
    (((0x6c, 0x58, 0x40), (0xa4, 0x8c, 0x64), (0xe4, 0xd8, 0xb4), (0xff, 0xfa, 0xe8)), 0),   # bone ossuary
    (((0x34, 0x16, 0x60), (0x84, 0x44, 0xdc), (0xa8, 0x68, 0xf4), (0xdc, 0xb0, 0xff)), 1),   # void sanctum
    (((0x7c, 0x50, 0x10), (0xc0, 0x88, 0x1c), (0xf0, 0xbc, 0x38), (0xff, 0xec, 0x94)), 0),   # golden temple
]

# sprite colours by letter (all of them are in Tiny Dungeon's own palette)
SPRITE = {'k': 0x3f2631, 'K': 0x262b44, 's': 0x52607c, 't': 0x5a6988, 'S': 0x8b9bb4, 'l': 0xc0cbdc,
          'w': 0xe4edf9, 'W': 0xffffff, 'b': 0x763b36, 'B': 0xbd6c4a, 'o': 0xcf8254, 'O': 0xeaa56c,
          'y': 0xfeae34, 'Y': 0xfee761, 'R': 0xe84537, 'p': 0x9b4ca3, 'P': 0xd176d0, 'g': 0x25956a,
          'G': 0x43e1b3, 'c': 0x75e3ff, 'C': 0x0099db}
# tinted colours: floor f/d/D/F, brick n/m/M/N/q
ENV = {'f': 0xeaa56c, 'd': 0xcf8254, 'D': 0xbd6c4a, 'F': 0xfec99c,
       'n': 0x52607c, 'm': 0x8b9bb4, 'M': 0xc0cbdc, 'N': 0x262b44, 'q': 0xe4edf9}

# ------------------------------------------------------------------ props: left half, mirrored
PROPS = {
'pot': """
........
........
....kkkk
...koooo
...kBBBB
....kkkk
...koOOO
..koOOOO
.koO1111
.koO3232
.koO1111
.koOOOOO
..kooooo
...kBBBB
....kkkk
""", 'cactus': """
......kk
.....kgG
.....kgG
.kk..kgG
kgGk.kgg
kgGk.kgG
kggkkkgG
.kggggGG
..kkkkgG
.....kgG
....kkkk
...koooo
...kBOOO
....kBoo
....kBoo
.....kkk
""", 'candles': """
........
.......7
.......8
..7...kw
..8...kw
.kwk..kl
.kwk..kl
.klk..kl
.klkkkkl
.kSSSSSS
..kkkkkS
......kS
......kS
.....kSS
....kSSS
....kkkk
""", 'urn': """
........
......kk
.....kSS
....kkkk
...ktSSl
..ktSSSl
..kt0000
..kt3030
..kt0000
...ktSSS
....ktSS
....kkkk
...ktSSS
...kkkkk
""", 'mushroom': """
........
....kkkk
..kkRRRR
.kRRWWRR
.kRRWWRR
kRRRRRRW
kRWRRRRW
krrrRRRR
.kkrrrrr
...kkkll
.....kww
.....klw
.....klw
....kllw
....kkkk
""", 'fern': """
........
.......k
..kk..k3
.k33k.k3
k3223kk2
k22k23k2
.kk.k232
..kkkk22
.k3333k2
k322223k
k2kkk222
.k..k122
....k111
.....kkk
""", 'coral': """
........
......kk
.....kPP
..kk.kPp
.kPPkkPp
.kPpkkPp
kkPpkkPp
kPkPpkPp
kPpkPPPp
.kPppPPp
..kkpPPp
....kpPp
....kppp
.....kkk
""", 'anchor': """
......kk
.....kSS
.....kSk
.....kSS
..kkkkSS
..kSSSSS
..kkkkSS
......kS
......kS
.kk...kS
kSSk..kS
ktSk..kS
.ktSkkkS
.ktSSSSS
..kkttSS
....kkkk
""", 'ore': """
........
......kk
....kk33
...k2k23
...k2k23
..kk1k22
.kbbkkkk
.kbBbb12
kbBBbbk2
kbBb33bb
kbbb21bB
.kkbbbbB
...kkkkk
""", 'cart': """
........
........
........
..kk3k23
.k32232k
kkkkkkkk
kSSSSSSS
ktbbbbbb
ktbBBBBB
ktbbbbbb
.ktBBBBB
.ktbbbbb
..kkkkkk
..kSSk..
..kSSk..
...kk...
""", 'crystal': """
......KK
.....K23
.....K23
....K123
.K..K123
K3K.K123
K32KK123
K321K123
K321K123
.K21K122
.K210122
..K10012
...K0001
....KKKK
""", 'snowman': """
......KK
.....KWW
....KWWW
....KWkW
....KWWy
.....KWW
...KKRRR
..KWWWWR
.KWWWWWW
.KWWWWWk
.KlWWWWW
.KlWWWWk
..KlWWWW
...KllWW
....KKKK
""", 'drum': """
........
...kkkkk
..k33333
..k31213
..kkkkkk
..k2SSSS
..k3yyyy
..k2yykk
..ktykyk
..ktyyyy
..ktSSSS
..kkkkkk
..ktSSSS
..ktSSSS
...kkkkk
""", 'pipe': """
........
..kkkkkk
.kSSSSSS
.ktttttt
..kkkkkk
...ktSSl
...kt33l
...k3223
...k2S2l
...kt2Sl
...ktSSl
..kkkkkk
.kSSSSSS
.ktttttt
..kkkkkk
""", 'altar': """
........
..7.....
..8.....
.kRk....
.krk..kk
.krk.kww
.krk.kwk
kkkkkkww
kSSSSkwk
kkkkkkkk
.ktSSSSS
.ktSS232
.ktSSS33
.ktSSSS3
kSSSSSSS
kkkkkkkk
""", 'coffin': """
....kkkk
...kBBBB
..kBbbbb
.kBbbbbb
.kBbbbyy
.kBbbbyy
.kBbyyyy
..kBbbyy
..kBbbyy
..kBbbyy
...kBbbb
...kBbbb
...kBbbb
....kBBB
....kkkk
""", 'brazier': """
.......9
....9.98
...98.88
....8977
...98877
...98777
..kkkkkk
..k3k3k3
..ktttSS
...ktttS
....kkkk
......kS
.....ktS
...kktSS
..ktttSS
..kkkkkk
""", 'obsidian': """
........
.......k
......kK
.....kKt
..k..kK3
.kKk.kK2
.kK3kKKt
kKt2kK3K
kKK3KK2K
kKt2KK3t
kKKK3KKK
kKt2K2KK
.kkkkkkk
""", 'skulls': """
........
......kk
.....kww
....kwww
....kwkk
....kwww
..kkkkwk
.kwwwkkk
kwwwwwkw
kwkkwkkw
kwkkwkkw
kwwwwwkw
.kwkwkkk
..kkkk..
""", 'ribs': """
......kk
...kkkww
..kwwwww
.kwkkkkw
.kwk..kl
..kkkkkw
..kwwwww
.kwkkkkw
.kwk..kl
..kkkkkw
..kwwwww
..kwkkkw
...k..kl
......kw
.....kll
.....kkk
""", 'obelisk': """
.......k
......kt
.....kKt
....kKKt
....kK3K
....kKK3
....kKKt
....kK33
....kK3K
....kKKt
....kKK3
....kK3K
....kKKt
...ktttt
..ktKKKK
..kkkkkk
""", 'idol': """
........
....k...
...k3kkk
...k2333
...k2333
...k2k32
...k1233
....k122
...k2233
..k12CCC
..k12333
..k1k233
..k1k122
.kkkkkkk
.k122222
.kkkkkkk
""", 'goldurn': """
....kkkk
...k2333
....k122
.kk.k233
k2kk2333
k2k12333
k2k1CCCC
.kk1CcCc
..k1CCCC
..k12333
...k1233
....k123
.....k12
....k123
...k1223
...kkkkk
"""}

# small things lying on the floor ('.' = floor)
FLOOR = {
'bones': """
................
................
..k.........kk..
.kwk.......kwwk.
.kwwk.....kwkwk.
..kkwk....kwwwk.
....kwk....kkk..
.....kwkk.......
......kwwk......
......kwk.......
.......k........
...kk...........
..kwwkkkkk......
...kwwwwwwk.....
....kkkkkk......
................
""", 'skull': """
................
................
................
.....kkkkk......
....kwwwwwk.....
...kwwwwwwwk....
...kwkkwkkwk....
...kwkkwkkwk....
...klwwkwwlk....
....kwwwwwk.....
....klklklk.....
.....kkkkk......
..........k.....
.........kwk....
..........k.....
................
""", 'grass': """
................
...3......3.....
.3.2.3...32.....
..322.....2.3...
...1....3.12....
..........1.....
................
................
......3.........
...3..2.3.......
...23.23.....3..
....2.2....3.2..
....112.....22..
............1...
................
................
""", 'flowers': """
................
..W.......2.....
.WYW.....323....
..W.......2.....
..2......P1.....
..1.....PYP.....
.........P......
.........2......
....W....1......
...WYW......W...
....W......WYW..
....2.......W...
....1.......2...
............1...
................
................
""", 'shell': """
................
................
................
..kkkk..........
.kPPPPk.........
kPpPpPPk........
kPpPpPPk....F...
.kPpPPk..F......
..kkkk..........
..........kk....
.....F...kOOkk..
......kkkkOOOk..
......kOOOOOk...
.......kkOOk....
........kOk.....
.........k......
""", 'shards': """
................
...kk...........
..k32k......k...
..k21k.....k3k..
...kk......k2k..
............k...
................
......kkk.......
.....kbBBk......
.....kbbBk......
......kkk...kk..
..k........k32k.
.k2k.......k21k.
..k.........kk..
................
................
""", 'snow': """
................
................
...3333.........
..333333........
..1333311.......
...11111........
................
..........333...
........3333333.
........1333331.
.........11111..
..333...........
.33333..........
..111...........
................
................
""", 'splat': """
................
.........2......
..2.............
.....222....2...
....211222......
...21111122.....
...2111111122...
....21111112....
.2...211112..2..
......211122....
....2..2212.....
.........2......
..22........2...
..12....2.......
................
................
""", 'cinders': """
................
..NN............
.NNNN.....2.....
..NN............
.......NN.......
...3..NNNN......
.......NN....N..
............NNN.
.............N..
....N...........
...NNN...1......
....N.......NN..
...........NNNN.
..2.........NN..
......NN........
................
""", 'bubbles': """
................
...000..........
..01110.........
..01330....0....
..01110...030...
...000.....0....
................
......0000......
.....011110.....
....01113310....
....01113310....
.....011110.....
..0...0000......
.030.........0..
..0.........030.
.............0..
""", 'stars': """
................
...3............
................
...........2....
..........232...
...........2....
.....1..........
................
..2..........3..
.232............
..2.....3.......
.......323......
........3.......
...1............
.............2..
................
""", 'drift': """
................
................
...FFFFF........
.FF.....FFF.....
...........FF...
................
.......FFFF.....
.....FF....FFFF.
................
................
..FFFFF.........
FF.....FFFF.....
...........FFF..
................
................
................
""", 'rail': """
................
................
..kkkk....kkkk..
..kOBk....kOBk..
wwwwwwwwwwwwwwww
SSSSSSSSSSSSSSSS
kkkkkkkkkkkkkkkk
..kOBk....kOBk..
..kOBk....kOBk..
..kOBk....kOBk..
wwwwwwwwwwwwwwww
SSSSSSSSSSSSSSSS
kkkkkkkkkkkkkkkk
..kobk....kobk..
..kkkk....kkkk..
................
"""}

# wall ornaments ('.' = brick)
WALLS = {
'glyphs': """
................
................
.NNNNNNNNNNNNNN.
.NFFFFFFFFFFFFN.
.NF1FF11FFF1FFN.
.NF1F1FF1F111FN.
.NF1FF11FFF1FFN.
.NF1FFFFFF1F1FN.
.NFFFFFFFFFFFFN.
.NF11F1F1F11FFN.
.NFF1F111FF11FN.
.NNNNNNNNNNNNNN.
""", 'niche': """
................
.....NNNNNN.....
....NKKKKKKN....
...NKKKKKKKKN...
...NKKwwwwKKN...
...NKwwwwwwKN...
...NKwkwwkwKN...
...NKwkwwkwKN...
...NKKwwwwKKN...
...NKKwkkwKKN...
...NMMMMMMMMN...
...NNNNNNNNNN...
""", 'shelf': """
................
................
..NNNNNNNNNNNN..
.NKKKKKKKKKKKKN.
.NKwwwKKKwwwKKN.
.NwwwwwKwwwwwKN.
.NwkwkwKwkwkwKN.
.NKwwwKKKwwwKKN.
.NKwkwKKKwkwKKN.
.NMMMMMMMMMMMMN.
..NNNNNNNNNNNN..
""", 'chains': """
...tt......tt...
...lS......lS...
...tt......tt...
...lS......lS...
...tt......tt...
...lS......lS...
..kkkk.....tt...
..klSk.....lS...
..k..k.....tt...
..k..k....kkkk..
..kSSk....klSk..
...kk.....k..k..
..........kSSk..
...........kk...
""", 'drain': """
................
.....NNNNNN.....
....NMMMMMMN....
...NMKKKKKKMN...
...NMK0KK0KMN...
...NMKK00KKMN...
...NMK1231KMN...
...NMM1232MMN...
....NN1322NN....
......1232......
......1231......
......2131......
......1232......
......1321......
.....112321.....
....11223321....
""", 'rune': """
................
.....NNNNNN.....
....NKKKKKKN....
....NKK3KKKN....
....NK323KKN....
....NKK3K3KN....
....NKK3323N....
....NKK2KKKN....
....NK23KKKN....
....NKK2KKKN....
....NKKKKKKN....
.....NNNNNN.....
""", 'eye': """
................
................
.....NNNNNN.....
...NN222222NN...
..N2233333322N..
.N223WKKKK3322N.
.N223KKKKKK322N.
..N2233KK3322N..
...NN222222NN...
.....NNNNNN.....
......N..N......
""", 'sun': """
................
................
.......3........
....3..2..3.....
.....22222......
.....23332......
..32223332223...
.....23332......
.....22222......
....3..2..3.....
.......3........
................
""", 'mosaic': """
................
................
NNNNNNNNNNNNNNNN
2222222222222222
CCC2CCCCCCC2CCCC
CC232CCCCC232CCC
C23332CCC23332CC
CC232CCCCC232CCC
CCC2CCCCCCC2CCCC
1111111111111111
NNNNNNNNNNNNNNNN
""", 'beams': """
bbbbbbbbbbbbbbbb
BOOOOOOOOOOOOOOB
BoooooooooooooBB
kkkkkkkkkkkkkkkk
.kBok......kBok.
.kBok......kBok.
.kBok......kBok.
.kBok......kBok.
.kBok......kBok.
.kBok......kBok.
.kBok......kBok.
.kBok......kBok.
.kBok......kBok.
.kBok......kBok.
.kBok......kBok.
.kkkk......kkkk.
"""}


def build(tiles, sprite_idx, env_idx, scene_idx, flame_idx, darkred_idx):
    """-> list of len(SCENE) * SET tiles (colour indices, None = transparent)"""
    rgb = lambda v: (v >> 16, (v >> 8) & 255, v & 255)
    C = {k: sprite_idx[rgb(v)] for k, v in SPRITE.items()}
    C.update({k: env_idx[rgb(v)] for k, v in ENV.items()})
    C.update({str(i): c for i, c in enumerate(scene_idx)})
    C.update({'7': flame_idx[0], '8': flame_idx[1], '9': flame_idx[2], 'r': darkred_idx})
    face, floor = tiles[40], tiles[48]

    def rows(txt):
        out = [r.replace(' ', '') for r in txt.strip('\n').split('\n')]
        assert len(out) <= TS, txt
        return out

    def over(base, txt):
        p = [list(r) for r in base]
        for y, r in enumerate(rows(txt)):
            assert len(r) == TS, (len(r), r)
            for x, ch in enumerate(r):
                if ch != '.': p[y][x] = C[ch]
        return p

    def prop(name):
        r = rows(PROPS[name])
        p = [[None] * TS for _ in range(TS)]
        top = TS - len(r)                          # stands on the bottom of the cell
        for y, half in enumerate(r):
            assert len(half) == 8, (name, half)
            for x, ch in enumerate(half + half[::-1]):
                if ch != '.': p[top + y][x] = C[ch]
        return p

    wall = lambda name: over(face, WALLS[name])
    flat = lambda name: over(floor, FLOOR[name])

    def drips(lens, body, light, edge, tip=None):
        """things that hang from the top of a wall: (x, width, length)"""
        p = [list(r) for r in face]
        for x0, w, n in lens:
            for y in range(n):
                left = n - y                       # narrows towards the tip
                ww = w if left > w else max(1, left)
                a = x0 + (w - ww) // 2
                for x in range(a - 1, a + ww + 1):
                    if 0 <= x < TS:
                        p[y][x] = C[edge] if x in (a - 1, a + ww) else C[light if x == a else body]
            if n < TS: p[n][x0 + (w - 1) // 2] = C[tip or edge]
        return p

    def vines(seed, lens):
        rnd = random.Random(seed)
        p = [list(r) for r in face]
        for x0, n in lens:
            x = x0
            for y in range(n):
                p[y][x] = C['1']
                if y % 3 == 1:
                    s = -1 if (y // 3 + x0) & 1 else 1
                    for dx, dy, c in ((1, 0, '3'), (2, 0, '2'), (1, 1, '2'), (2, -1, '3')):
                        X, Y = x + s * dx, y + dy
                        if 0 <= X < TS and 0 <= Y < TS: p[Y][X] = C[c]
                if rnd.random() < 0.25: x = max(1, min(14, x + rnd.choice((-1, 1))))
        return p

    def sun():
        """a sun on a dark round plate, so that it stands out on any brick"""
        p = [list(r) for r in face]
        for y in range(TS):
            for x in range(TS):
                d = math.hypot(x - 7, y - 6.5)
                if d <= 7: p[y][x] = C['1' if d > 6.1 else 'N']
        return over(p, WALLS['sun'])

    def web(col1, col2):
        p = [list(r) for r in face]
        for a in (0.05, 0.42, 0.79, 1.16, 1.53):
            for i in range(0, 28):
                r = i / 2
                x, y = int(r * math.cos(a)), int(r * math.sin(a))
                if x < TS and y < 13: p[y][x] = C[col2]
        for rad in (4, 7.5, 11):
            for i in range(0, 80):
                a = i / 80 * math.pi / 2
                r = rad - 1.0 * abs(math.sin(a * 4.25))
                x, y = int(r * math.cos(a)), int(r * math.sin(a))
                if x < TS and y < TS: p[y][x] = C[col1]
        return p

    def chunks(spots):
        p = [list(r) for r in face]
        for x0, y0, w, h in spots:
            for y in range(-1, h + 1):
                for x in range(-1, w + 1):
                    if (x in (-1, w)) and (y in (-1, h)): continue
                    X, Y = x0 + x, y0 + y
                    if 0 <= X < TS and 0 <= Y < TS:
                        p[Y][X] = C['N' if x in (-1, w) or y in (-1, h) else '3' if y == 0 and x < w - 1
                                    else '1' if y == h - 1 else '2']
        return p

    def cracks(base, w, h, seed, start, n, glow):
        """thin branching cracks"""
        rnd = random.Random(seed)
        hot = set()
        for sx, sy, ang in start:
            x, y, a = sx, sy, ang
            todo = [(x, y, a, n)]
            while todo:
                x, y, a, left = todo.pop()
                while left > 0:
                    left -= 1
                    a += rnd.uniform(-0.55, 0.55)
                    x += math.cos(a); y += math.sin(a)
                    if not (1 <= x < w - 1 and 1 <= y < h - 1): break
                    hot.add((int(x), int(y)))
                    if rnd.random() < 0.10 and left > 4: todo.append((x, y, a + rnd.choice((-1.1, 1.1)), left // 2))
        p = [list(r) for r in base]
        if glow:
            for x, y in hot:
                for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                    p[y + dy][x + dx] = C['0']
            for x, y in hot:
                p[y][x] = C['123'[(x + y * 2) // 3 % 3]]
        else:
            for x, y in hot:
                p[y + 1][x] = C['F' if glow is None else '3']
            for x, y in hot: p[y][x] = C['D' if glow is None else '0']
        return p

    big = [[floor[y % TS][x % TS] for x in range(32)] for y in range(32)]

    def blob(base, w, h, seed, rx, ry, bands='123', rim='0', lip='d'):
        """a puddle with an uneven edge; the colour bands move when they are cycled"""
        rnd = random.Random(seed)
        ph = [rnd.uniform(0, 6.28) for _ in range(4)]
        cx, cy = w / 2 - 0.5, h / 2 - 0.5
        def dist(x, y):
            a = math.atan2((y - cy) / ry, (x - cx) / rx)
            e = 1 + 0.10 * math.sin(2 * a + ph[0]) + 0.09 * math.sin(3 * a + ph[1]) + 0.05 * math.sin(5 * a + ph[2])
            return math.hypot((x - cx) / rx, (y - cy) / ry) / e
        p = [list(r) for r in base]
        ins = lambda x, y: dist(x, y) <= 1
        for y in range(h):
            for x in range(w):
                if ins(x, y):
                    edge = not (ins(x - 1, y) and ins(x + 1, y) and ins(x, y - 1))
                    if edge or not ins(x, y - 2): p[y][x] = C[rim]
                    else:
                        v = math.sin(x * 0.55 + ph[3]) * 1.1 + y * 0.75 + math.sin(y * 0.4 + x * 0.2)
                        p[y][x] = C[bands[int(v) % len(bands)]]
                elif ins(x, y - 1): p[y][x] = C[lip]
        return p

    def circle(draw):
        """32x32 emblem: draw(r, angle, x, y) -> colour letter or None"""
        p = [list(r) for r in big]
        for y in range(32):
            for x in range(32):
                dx, dy = x - 15.5, y - 15.5
                c = draw(math.hypot(dx, dy), math.atan2(dy, dx), dx, dy)
                if c: p[y][x] = C[c]
        return p

    def medallion(r, a, dx, dy):
        k = (a / math.pi * 8) % 2
        if r > 14.6: return None
        if r > 13.4: return '0'
        if r > 10.6: return '1' if int((a + math.pi) / math.pi * 12) & 1 else '3'
        if r > 9.6: return '0'
        if r < 2.6: return '3' if r < 1.6 else '0'
        star = 4 + 5.2 * abs(1 - k)
        return '2' if r < star else '3' if r < star + 1 else 'd'

    def gold_medallion(r, a, dx, dy):
        if r > 14.8: return None
        if r > 13.6: return '1'
        if r > 12.4: return '3'
        if r > 11.4: return '1'
        d = abs(dx) + abs(dy)
        if d < 3: return '3'
        if d < 4.2: return '1'
        if abs(abs(dx) - abs(dy)) < 1.2 and r < 10: return '2'
        if d < 9: return 'C' if (int(abs(dx)) + int(abs(dy))) % 4 else '3'
        if d < 10.4: return '2'
        return 'D'

    def ritual(ring, line):
        pts = [(12.2 * math.sin(i * 4 * math.pi / 5), -12.2 * math.cos(i * 4 * math.pi / 5)) for i in range(6)]
        def f(r, a, dx, dy):
            if 12.6 < r < 14.4: return ring
            for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
                L = math.hypot(x1 - x0, y1 - y0)
                t = ((dx - x0) * (x1 - x0) + (dy - y0) * (y1 - y0)) / L
                if 0 <= t <= L and abs((dx - x0) * (y1 - y0) - (dy - y0) * (x1 - x0)) / L < 0.75: return line
            return None
        return f

    def runes(r, a, dx, dy):
        s = int((a + math.pi) / (2 * math.pi) * 24)
        if 14.0 < r < 15.4: return '123'[s // 2 % 3]
        if 9.0 < r < 10.4: return '123'[(s // 2 + 1) % 3]
        if 10.9 < r < 13.4 and s % 3 == 0: return '3'
        if 10.4 <= r <= 14.0: return '0'
        if r < 9.0:
            d = abs(dx) + abs(dy)
            if d < 2.5: return '3'
            if 5 < d < 6.6: return '2'
            if min(abs(dx), abs(dy)) < 0.8 and r > 6: return '1'
        return None

    def slab():
        p = [list(r) for r in big]
        for y in range(3, 29):
            for x in range(6, 26):
                e = x in (6, 25) or y in (3, 28)
                p[y][x] = C['0' if e else '3' if y == 4 or x == 7 else '1' if y == 27 or x == 24 else '2']
        for y in range(8, 20):
            for x in (15, 16): p[y][x] = C['0']; p[y][17] = C['3']
        for x in range(11, 21): p[11][x] = p[12][x] = C['0']; p[13][x] = C['3'] if x not in (15, 16) else C['0']
        for y in (22, 24): 
            for x in range(10, 22):
                if (x * 7 + y) % 5: p[y][x] = C['1']
        return p

    def beast():
        """skeleton of something large: spine, ribs, skull"""
        p = [list(r) for r in big]
        bone = set()
        for x in range(3, 23): bone |= {(x, 15), (x, 16)}
        for k, x in enumerate((6, 10, 14, 18)):
            for s in (-1, 1):
                for i in range(1, 10 - abs(k - 2)):
                    bone.add((x + int(2.2 * math.sin(i / 3.0)), (15 if s < 0 else 16) + s * i))
        for y in range(10, 22):
            for x in range(21, 31):
                if ((x - 25.5) / 5) ** 2 + ((y - 15.5) / 5.4) ** 2 <= 1: bone.add((x, y))
        for x, y in bone:
            for dx in (-1, 0, 1):
                for dy in (-1, 0, 1):
                    if 0 <= x + dx < 32 and 0 <= y + dy < 32 and (x + dx, y + dy) not in bone: p[y + dy][x + dx] = C['0']
        for x, y in bone: p[y][x] = C['3' if (x, y + 1) in bone or y < 15 else '2']
        for y in (12, 13, 17, 18):
            for x in (26, 27): p[y][x] = C['0']
        for x in range(4, 22, 3): p[15][x] = p[16][x] = C['1']
        return p

    def inlay():
        p = [list(r) for r in floor]
        for y in range(TS):
            for x in range(TS):
                d = abs(x - 7.5) + abs(y - 7.5)
                if d <= 7: p[y][x] = C['1' if d > 6 else '3' if d > 5 else '1' if d > 4 else 'C' if d > 1 else '3']
        return p

    def pond(p):
        """glints on ice"""
        for x, y, n in ((9, 9, 5), (12, 12, 7), (18, 19, 5), (7, 17, 3)):
            for i in range(n): p[y - i][x + i] = C['3']
        return p

    cut = lambda p: [[r[x:x + TS] for r in p[y:y + TS]] for y in (0, 16) for x in (0, 16)]
    small = lambda *a, **k: blob(floor, TS, TS, *a, **k)
    pool = lambda *a, **k: blob(big, 32, 32, *a, **k)
    ice = [(1, 2, 7), (5, 3, 11), (10, 2, 6), (13, 2, 9)]
    sets = [
        [wall('glyphs'), sun(), prop('pot'), prop('cactus'),
         flat('drift'), cracks(floor, TS, TS, 3, [(2, 5, 0.3)], 13, None)] + cut(circle(medallion)),
        [web('3', '2'), wall('niche'), prop('candles'), prop('urn'),
         flat('bones'), cracks(floor, TS, TS, 11, [(3, 3, 0.8)], 13, None)] + cut(slab()),
        [vines(1, [(2, 13), (6, 8), (11, 14)]), vines(2, [(4, 6), (9, 11), (13, 7)]), prop('mushroom'), prop('fern'),
         flat('grass'), flat('flowers')] + cut(pool(4, 13, 11, bands='1121232', rim='1', lip='1')),
        [wall('drain'), drips([(1, 2, 5), (4, 2, 9), (8, 3, 6), (13, 2, 11)], '1', '3', '0'),
         prop('coral'), prop('anchor'), small(2, 6.0, 4.4), flat('shell')] + cut(pool(9, 13, 10)),
        [wall('beams'), chunks([(2, 3, 3, 3), (9, 2, 4, 3), (5, 9, 4, 3), (12, 9, 2, 3)]), prop('ore'), prop('cart'),
         flat('shards'), flat('rail')] + cut(cracks(big, 32, 32, 21, [(3, 8, 0.4), (28, 22, 3.6)], 30, 0)),
        [drips(ice, '2', '3', '0'), drips([(2, 3, 5), (7, 2, 12), (11, 3, 8)], '2', '3', '0'), prop('crystal'), prop('snowman'),
         flat('snow'), cracks(floor, TS, TS, 8, [(2, 8, 0.1)], 14, 0)] + cut(pond(pool(6, 13.5, 11, bands='22212222', rim='0', lip='3'))),
        [wall('drain'), drips([(2, 3, 9), (7, 2, 13), (11, 4, 7)], '2', '3', '0'), prop('drum'), prop('pipe'),
         small(5, 6.0, 4.6), flat('bubbles')] + cut(pool(12, 13, 10.5)),
        [wall('chains'), drips([(1, 2, 6), (5, 3, 12), (10, 2, 8), (13, 2, 4)], '2', '3', '0'), prop('altar'), prop('coffin'),
         flat('splat'), flat('bones')] + cut(circle(ritual('1', '2'))),
        [cracks(face, TS, TS, 4, [(2, 2, 0.7), (13, 3, 2.0)], 13, 1), drips([(2, 2, 7), (6, 4, 13), (12, 2, 9)], '2', '3', '0'),
         prop('brazier'), prop('obsidian'), cracks(floor, TS, TS, 15, [(2, 4, 0.5)], 14, 1), flat('cinders')]
        + cut(cracks(big, 32, 32, 33, [(3, 5, 0.6), (27, 6, 2.3), (5, 26, -0.5)], 28, 1)),
        [wall('niche'), wall('shelf'), prop('skulls'), prop('ribs'), flat('bones'), flat('skull')] + cut(beast()),
        [wall('rune'), wall('eye'), prop('crystal'), prop('obelisk'), flat('stars'),
         cracks(floor, TS, TS, 9, [(2, 4, 0.6)], 14, 1)] + cut(circle(runes)),
        [sun(), wall('mosaic'), prop('goldurn'), prop('idol'), inlay(), cracks(floor, TS, TS, 3, [(2, 5, 0.3)], 13, None)]
        + cut(circle(gold_medallion)),
    ]
    for s in sets: assert len(s) == SET, len(s)
    return [t for s in sets for t in s]
