"""方块儿歌的道具。坐标以 y 向上，+z 朝前，beat=0 是认词和留屏用的完整姿势。"""
from math import cos, radians, sin

INK, NAVY, STEEL, SILVER = "#1c2336", "#24375c", "#556c8d", "#aec9de"
WHITE, ICE, GLASS, BLUE = "#fffaf0", "#d8f6ff", "#66dafb", "#1671df"
RED, CHERRY, ORANGE, GOLD = "#f63332", "#aa1933", "#ff8126", "#ffcc25"
TEAL, MINT, GREEN, VIOLET = "#00a199", "#57efc4", "#72bf36", "#8353d9"
PINK, SKIN, WOOD, COCOA = "#ff7191", "#ffb677", "#ab562f", "#612f26"
RAINBOW = RED, ORANGE, GOLD, GREEN, TEAL, BLUE, VIOLET


def tilted(box, angle, cx, cy):
    """在正面绕支点摆动，适用于琴颈、琴弓或手臂。"""
    c, s = cos(radians(angle)), sin(radians(angle))

    def part(x, y, z, w, h, d, color, rz=0):
        x, y = x - cx, y - cy
        box(cx + c*x - s*y, cy + s*x + c*y, z, w, h, d, color, 0, 0, angle + rz)

    return part


def sparkle(b, x, y, z, color=GOLD, size=1):
    b(x, y, z, size*.55, size*2, size*.55, color)
    b(x, y, z, size*1.6, size*.55, size*.55, color)


def rays(b, x, y, z, color, size=1):
    for side in (-1, 0, 1):
        b(x + side*size, y + size*(1.5 - .45*abs(side)), z, .35*size, size, .4*size,
          color, rz=-side*36)


def wheel(b, x, y, r, z, beat):
    for side in (-1, 1):
        def plate(scale, depth, color):
            for w, h in ((2, 1.25), (1.25, 2)):
                b(x, y, side*(z+depth*r), r*w*scale, r*h*scale, .6*r, color)
        plate(1, 0, INK)
        plate(.63, .08, SILVER)
        b(x, y, side*(z+.41*r), r*.72, r*.72, .19*r, STEEL, 0, 0, -beat*30)


def vehicle(b, word, beat):
    van, car = word == "van", word == "car"
    ambulance = word == "ambulance"
    paint = TEAL if van else WHITE if ambulance else RED
    length = 6 if car else 7
    if van:
        # 车往前开，排气一朵朵冒出来。
        raw = b

        def b(x, y, z, *args):
            raw(x + beat*.7, y, z, *args)

        for i in range(beat):
            raw(-7.6-i, 1.4+i*.54, 2, .95, .7+i*.3, .95, ICE)
    b(0, 1.6, 0, length*2+.3, 1, 5.6, NAVY)
    b(0, 3.04, 0, length*2, 2.85, 5.9, paint)
    b(0, 2.15, 0, length*2+.9, .64, 6.12, SILVER)
    b(length+.05, 3.1, 0, .32, 1.15, 2.8, INK)
    for y in (2.85, 3.35):
        b(length+.26, y, 0, .21, .16, 2.68, STEEL)
    for side in (-1, 1):
        wheel(b, (length-2.55)*side, 1.52, 1.52, 2.78, beat if van else 0)
        b(length, 3.36, side*2.16, .36, .96, 1.07, WHITE if not beat else GOLD)
        b(-length, 3.25, side*2.5, .31, 1.25, .95, ORANGE)
    if car:
        b(-.8, 5.14, 0, 6.65, 1.9, 5.23, NAVY)
        b(-.8, 6.26, 0, 6.98, .51, 5.5, RED)
        b(2.69, 5.19, 0, .43, 1.72, 4.89, GLASS)
        for x in (-2.43, .76):
            b(x, 5.18, 0, 2.78, 1.52, 5.44, GLASS)
        b(-.73, 4.95, 0, .51, 2.38, 5.57, RED)
        for z in (-1, 1):
            b(4.52, 4.45, z*.65, 3, .12, .71, WHITE)
        if beat:
            for i in range(beat):
                b(6.98+i*.92, 4.06, 1, .53, 2.2+i*.96, .65, GOLD, 0, 0, -17)
        return
    b(4.5, 5.73, 0, 4.98, 2.93, 5.83, paint)
    b(7, 5.75, 0, .18, 2.26, 5.25, GLASS)
    b(4.75, 5.8, 0, 3.5, 2.18, 6.02, GLASS)
    b(4.56, 7.39, 0, 5.23, .48, 6.05, WHITE)
    b(3.57, 4.12, 0, .98, .33, 6.06, STEEL)
    if van:
        b(-2.5, 5.66, 0, 9.05, 2.79, 5.81, paint)
        b(-2.56, 7.39, 0, 9.05, .48, 6.03, WHITE)
        for x in (-4.75, -.45):
            b(x, 5.78, 0, 3.71, 2.11, 5.99, NAVY)
            b(x-.09, 5.87, 0, 3.23, 1.66, 6.06, GLASS)
        b(0, 3.58, 0, 14.03, .66, 6.03, GOLD)
        return
    if ambulance:
        b(-2.53, 6, 0, 9.03, 5.24, 6.24, WHITE)
        b(-2.53, 3.8, 0, 9.05, .64, 6.35, RED)
        b(-2.53, 8.56, 0, 9.1, .41, 6.4, ICE)
        for w, h in ((3.63, 1.24), (1.24, 3.63)):
            b(-2.53, 6.31, 0, w, h, 6.54, TEAL)
    else:
        b(-2.55, 5.37, 0, 8.91, 2.42, 5.81, RED)
        for x in (-4.8, -.38):
            b(x, 4.92, 0, 3.65, 2.7, 6.03, STEEL)
            for j in range(4):
                b(x, 4.11+j*.55, 0, 3.46, .34, 6.16, SILVER)
        b(-2.81, 7.44, 0, 7, 1.65, 3, NAVY)
        for y in (8.25, 9.85):
            b(-.35, y, 1, 13.68, .5, 1, GOLD)
        for j in range(10):
            b(-6.49+j*1.36, 9.04, 1, .39, 1.53, .79, ORANGE)
    z = 1.64 if ambulance else 2.43
    b(4.54, 7.82, z, 3.14, .45, 1.27, NAVY)
    for side, color in ((-1, RED), (1, BLUE)):
        lit = beat and (beat == 3 or (side == 1) == (beat == 2))
        flash = "#ff9581" if side < 0 else "#89f4ff"
        b(4.54+side*.75, 8.53, z, 1.33, 1.06, 1.21, flash if lit else color)
        if lit:
            rays(b, 4.54+side*.75, 9.12, z+.3, color)


def strings(box, violin, beat):
    b = tilted(box, -22, 0, 7)
    body = "#bd4a21" if violin else "#ec9028"
    for y, w, h in ((1.25, 4.4, 1.2), (2.8, 6.05, 2.4), (4.35, 4, 1.25),
                    (5.62, 5.37, 1.83), (6.8, 3.4, .72)):
        b(0, y, 0, w, h, 1.78, COCOA)
        b(0, y, .56, w-.26, h+.08, 1, body)
    b(0, 9.15, 0, 1.04, 5.9, 1.16, WOOD)
    b(0, 8.51, .82, 1.16, 6.99, .72, NAVY)
    b(0, 12.94, .42, 1.79, 2.53, 1.51, COCOA)
    for j in range(3):
        b(0, 12.03+j*.83, .45, 2.65, .43, .54, GOLD)
    if violin:
        b(0, 2.15, 1.13, 1.23, 2.35, .44, INK)
        b(0, 3.3, 1.48, 2.11, .48, .47, GOLD)
        for side in (-1, 1):
            b(side*1.36, 4.4, 1.18, .39, 1.69, .36, COCOA, -side*13)
        bow = tilted(box, (13, 25, 16, 28)[beat], -1, 4.75)
        x = (4.6, 2.32, 4.72, 1.53)[beat]
        bow(x, 4.75, 2.12, 10.23, .35, .34, WHITE)
        bow(x, 5.22, 2.18, 10.34, .35, .46, COCOA)
        bow(x+4.88, 4.89, 2.23, 1.05, 1, .6, NAVY)
    else:
        b(0, 4.24, 1.19, 2.27, 2.21, .44, COCOA)
        b(0, 4.24, 1.22, 1.77, 1.71, .49, INK)
        b(0, 2, 1.27, 2.56, .67, .41, WOOD)
        for j in range(6):
            b(0, 6.16+j*.88, 1.23, 1.15, .14, .18, SILVER)
        if beat:
            b((0, -1.36, .22, 1.55)[beat], 4.31, 1.93, 1.23, 1.2, .47, TEAL, 37)
    for i in (-1, 0, 1):
        b(i*.41, 7.53, 1.51, .116, 10.32, .12, WHITE)
    if beat:
        x, y = -4+beat*.5, 8+beat
        box(x, y, 1, 1.32, 1.12, .74, BLUE)
        box(x+.44, y+1.4, 1, .44, 2.63, .66, BLUE)
        box(x+1.16, y+2.48, 1, 1.39, .64, .72, BLUE)


def face(b, y, hair, shut=False):
    b(0, y, 0, 6.44, 5.5, 4.8, SKIN)
    b(0, y+2.72, 0, 6.9, 1.41, 5.16, hair)
    b(-1.48, y+1.92, 2.48, 3.78, 1.06, .63, hair)
    for side in (-1, 1):
        b(side*3.29, y+1, 0, .65, 2.86, 4.85, hair)
        b(side*3.43, y-.66, .54, .68, 1.23, 1.05, SKIN)
        b(side*1.56, y, 2.41, .91, .34 if shut else 1.12, .26, INK)
        if not shut:
            b(side*1.56-.18, y+.27, 2.56, .32, .31, .1, WHITE)
        b(side*2.09, y-.93, 2.45, .88, .44, .17, PINK)
    b(0, y-1.25, 2.43, 1.06, .38, .18, CHERRY)


def person(b, word, beat):
    if word == "hat":
        face(b, 2.77, COCOA)
        y = (6.12, 8.3, 7.2, 6.12)[beat]
        b(0, y+1.41, 0, 8.47, 3.14, 6.1, RED)
        b(0, y+3.39, 0, 7.13, 1.05, 5.44, RED)
        b(0, y+4.09, 0, 1.71, .53, 1.56, GOLD)
        b(0, y-.08, 2.05, 8.52, .77, 5.52, CHERRY)
        b(0, y, 4.76, 7.62, .63, 1.31, RED)
        sparkle(b, 0, y+1.89, 3.1, GOLD, 1.21)
        if beat == 3:
            sparkle(b, 5.03, y+3.13, 1.63)
    elif word == "quiet":
        face(b, 5.57, INK, beat == 2)
        b(0, 1.53, 0, 7.72, 3.09, 4.72, TEAL)
        b(0, 4.39, 2.59, 1.64, .83, .33, CHERRY)
        b(.79, 1.45, 3.24, 2.57, 2.55, 1.41, SKIN)
        b(.29, 3.65+beat*.13, 3.24, .92, 3.51, 1.21, SKIN)
        if beat:
            for i in range(beat):
                b(3.3+i, 4.39, 3.16, .54, 1.06+i*.55, .46, GLASS, 0, 0, 12)
    else:
        face(b, 8.93, WOOD)
        b(0, 7, -1.34, 7.23, 7.52, 3.42, WOOD)
        b(0, 1.36, 0, 8.46, 2.73, 5.86, VIOLET)
        b(0, 3.05, 0, 7.23, 2.22, 5.21, VIOLET)
        b(0, 5.1, 0, 5.36, 2.83, 4.26, PINK)
        b(0, 3.94, 0, 5.93, .62, 4.75, GOLD)
        b(0, 5.84, 2.27, 1.23, 1.25, .56, GOLD, 0, 0, 45)
        b(0, 12.61, 0, 6.23, 1.38, 4.52, GOLD)
        for side in (-1, 0, 1):
            b(side*2.44, 13.68, 0, 1.34, 1.61 if side else 2.81, 4.46, GOLD)
            b(side*2.44, 12.87, 2.36, .82, .82, .53, TEAL if side else RED, 0, 0, 45)
        b(-3.32, 4.86, .53, 1.77, 2.32, 2.35, PINK)
        b(-3.45, 3.46, .71, 1.29, 1.57, 1.61, SKIN)
        hand = tilted(b, (-51, -31, -64, -16)[beat], 3.25, 5.19)
        hand(3.25, 5.78, 1.43, 1.85, 2.7, 2.33, PINK)
        hand(3.25, 7.63, 1.43, 1.35, 2.14, 1.64, SKIN)
        hand(3.25, 9.12, 1.42, 1.97, 1.99, 1.7, SKIN)


def house(b, beat):
    b(0, 3.41, 0, 10.2, 6.52, 7.44, "#ffdb83")
    b(0, .47, 0, 10.64, .94, 7.8, STEEL)
    for side in (-1, 1):
        b(side*4.8, 3.82, 3.7, .76, 5.88, .58, WOOD)
        b(side*3.16, 3.73, 3.76, 2.48, 2.89, .35, WHITE)
        for dx in (-.49, .49):
            for dy in (-.63, .63):
                b(side*3.16+dx, 3.74+dy, 4, .82, 1, .23, GLASS)
        b(side*3.16, 2.27, 4, 2.68, .43, .82, WOOD)
    b(0, 2.53, 3.83, 3.55, 5.09, .71, COCOA)
    b(0, 2.39, 4.16, 2.83, 4.61, .28, TEAL)
    b(.82, 2.24, 4.38, .48, .48, .42, GOLD)
    b(0, .32, 4.57, 4.16, .64, 1.77, SILVER)
    for j in range(6):
        b(0, 7+j*.84, 0, 12.8-j*2, .93, 9.43, CHERRY if j == 0 else RED)
    b(3.32, 10, -2.3, 1.47, 4.21, 1.42, WOOD)
    b(3.32, 12.1, -2.3, 2.07, .63, 2, COCOA)
    if beat:
        # 伸出小拳头敲门，金色短线只在敲到门的瞬间出现。
        x = (0, -.33, .26, 0)[beat]
        b(x, 3.41, 5.12, 1.52, 1.51, 1.57, SKIN)
        b(x+.68, 3.27, 5.25, .76, .81, 1.2, SKIN)
        b(x, 2.49, 5.25, 1.53, .67, 1.65, BLUE)
        rays(b, x, 4.18, 4.63, GOLD, .89)


def igloo(box, beat):
    b = tilted(box, (0, -3, 3, -4)[beat], 0, .5)
    for j, width in enumerate((12, 12, 11, 9, 6)):
        n = 4 if j < 3 else 3
        for i in range(n):
            x = width*((i+.5)/n-.5)
            depth = width*(.77 if i in (0, n-1) else .94)
            b(x, .88+j*1.76, 0, width/n-.07, 1.69, depth, WHITE if (i+j)%3 else ICE)
        b(0, .88+j*1.76, 0, width-.29, 1.72, width*.71, "#9edcf5")
    b(0, 2.14, 5.7, 4.6, 4.31, 3.78, ICE)
    b(0, 4.53, 5.62, 3.16, 1.39, 3.21, WHITE)
    b(0, 1.61, 7.63, 2.73, 3.22, .29, NAVY)
    b(0, 3.37, 7.64, 1.88, 1.13, .24, NAVY)
    for side in (-1, 1):
        for i in range(2):
            b(side*1.93, 1.09+i*2.1, 7.43, 1.11, 1.98, 1.08, WHITE)
        if beat:
            x = side*(6+beat*.38)
            y = 7+side*(beat-2)
            for a in (-60, 0, 60):
                b(x, y, 2, .39, 2.46, .41, GLASS, a)


def jet(box, beat):
    b = tilted(box, (10, 19, 11, 24)[beat], -1, 5)
    b(0, 5, 0, 13.4, 2.34, 2.78, WHITE)
    b(6.95, 5, 0, 1.64, 1.59, 2.17, ICE)
    b(7.95, 5, 0, .97, .98, 1.35, RED)
    b(3.66, 6.46, 0, 3.19, 1.06, 2.32, NAVY)
    b(3.58, 7, 0, 2.29, .51, 1.66, GLASS)
    b(-4.94, 7.22, 0, 2.09, 4.7, .94, BLUE, 27)
    b(-5.82, 9.21, 0, 2.29, .79, .98, RED)
    b(-6.78, 5.01, 0, 1.07, 1.87, 2.28, STEEL)
    for side in (-1, 1):
        b(-1.13, 4.65, side*1.4, 11, .55, .19, BLUE)
        for j in range(5):
            b(-.38-j*.64, 4.54, side*(2.11+j*1.32), 4.52-j*.68, .65, 1.39,
              RED if j == 4 else BLUE)
        b(-5.42, 5.31, side*2.09, 2.32, .46, 2.34, BLUE)
        b(-.3, 3.77, side*4, 3.47, 1.33, 1.52, RED)
        b(1.46, 3.77, side*4, .28, .97, 1.19, INK)
    if beat:
        b(-7.74, 5, 0, 2, 1.64, 1.74, ORANGE)
        b(-8.4-beat*.51, 5, 0, beat+1.89, .96, 1, GOLD)


def kite(box, beat):
    b = tilted(box, (9, 24, -6, 14)[beat], 0, 6)
    y = 8.88+beat*.65
    for j in range(9):
        n = 5-abs(j-4)
        for side in (-1, 1):
            c = (RED if side == -1 else GOLD) if j >= 4 else (BLUE if side == -1 else TEAL)
            b(side*n/2, y+j-4, 0, n, 1.01, .68, c)
    b(0, y, .37, .27, 9.45, .32, WHITE)
    b(0, y, .37, 10.23, .33, .32, WHITE)
    for i in range(9):
        x = (1-cos(i*.43))*(1.67-beat*.23)
        v = y-4.38-i*.63
        b(x, v, 0, .44, .93, .36, COCOA, 42*sin(i*.43))
        if i in (2, 5, 8):
            for side in (-1, 1):
                b(x+.68*side, v, 0, .92, 1.16, .55, (PINK, ORANGE, RED)[i//3], 33*side)


def key(box, beat):
    b = tilted(box, (40, 19, 55, 1)[beat], 0, 6)
    for side in (-1, 1):
        b(-3.74, 6+side*2.39, 0, 4.43, 1.53, 1.59, GOLD)
        b(-3.74+side*2.25, 6, 0, 1.8, 3.59, 1.59, GOLD)
    b(2.67, 6.04, 0, 8.91, 1.63, 1.5, GOLD)
    b(2.62, 6.45, .76, 8.74, .43, .19, "#fff197")
    b(6.14, 4.56, 0, 1.98, 2.4, 1.46, ORANGE)
    b(3.03, 4.85, 0, 1.57, 1.88, 1.46, ORANGE)
    b(.29, 6.11, 0, .98, 2.37, 1.93, ORANGE)
    if beat:
        rays(b, 5.58, 7.42, 0, GOLD)


def robot(b, beat):
    light = (MINT, GOLD, GLASS, PINK)[beat]
    b(0, 4.5, 0, 5.75, 4.9, 3.94, BLUE)
    b(0, 4.71, 2, 4.31, 2.73, .42, WHITE)
    for i, color in enumerate((RED, GOLD, TEAL)):
        b(-1.28+i*1.28, 4.66, 2.3, .78, .98, .38, light if beat == i+1 else color)
    b(0, 7.02, 0, 3.44, 1.04, 3.19, NAVY)
    b(0, 9.98, 0, 7.67, 5.26, 4.36, ICE)
    b(0, 10.09, 2.17, 6.64, 3.92, .52, NAVY)
    b(0, 13.19, 0, .52, 1.72, .53, STEEL)
    b(0, 14.18, 0, 1.27, 1.28, 1.26, light if beat else RED)
    b(0, 9.24, 2.49, 1.38, .36+beat*.18, .25, light)
    for side in (-1, 1):
        b(side*4.08, 10, 0, .89, 2.69, 2.38, RED)
        b(side*1.63, 10.48, 2.54, 1.13, 1.39 if beat != 2 else .56, .28, light)
        b(side*1.53, 1.46, 0, 1.61, 2.33, 1.73, NAVY)
        b(side*1.53, .76, .4, 2.58, 1.52, 3.47, RED)
        raised = beat and (beat == 3 or (side == 1) == (beat == 1))
        arm = tilted(b, side*(125 if raised else 21), side*3.39, 5.44)
        arm(side*3.39, 5.44, 0, 1.53, 1.63, 2.38, ORANGE)
        arm(side*3.39, 3.69, 0, 1.21, 2.36, 1.34, STEEL)
        arm(side*3.39, 2.42, 0, 1.84, 1.63, 2.22, ICE)


def sock(box, beat):
    y = (12, 8, 10, 12)[beat]
    b = tilted(box, -8, 0, 5)
    if beat:
        b(0, (14+y)/2-.4, 0, 4.11, 14-y+1, 3.64, SKIN)
    b(0, (y+3)/2, 0, 4.74, y-3, 4.21, RED)
    b(0, y-.45, 0, 5.56, 1.67, 4.88, WHITE)
    b(0, y-1.93, 0, 4.85, .87, 4.33, TEAL)
    b(.82, 3.32, 0, 6.51, 2.33, 4.26, RED)
    b(2.48, 2.02, 0, 7.37, 3.43, 4.21, RED)
    b(-1.32, 1.79, 0, 2.19, 2.96, 4.36, WHITE)
    b(5.72, 1.98, 0, 2.22, 3.07, 4.23, WHITE)
    b(6.88, 2.23, 0, .63, 1.79, 3.48, ICE)
    sparkle(b, .19, 5.12, 2.14, GOLD, 1.29)


def train(b, beat):
    b(0, 2.51, 0, 14.23, 1.41, 5.33, RED)
    b(-4.12, 5.78, 0, 5.27, 6.18, 5.32, BLUE)
    b(-4.12, 6.87, 0, 3.49, 3.04, 5.54, GOLD)
    b(-4.12, 6.87, 0, 2.72, 2.27, 5.73, NAVY)
    b(-4.12, 9.46, 0, 6.62, 1.24, 6.14, RED)
    b(2.56, 5.03, 0, 8.09, 3.94, 4.88, TEAL)
    b(2.56, 5.13, 0, 8.09, 4.96, 3.54, TEAL)
    for x in (.12, 5.57):
        b(x, 5.13, 0, .53, 4.45, 5.11, GOLD)
    b(6.75, 5.15, 0, .75, 4.13, 4.15, NAVY)
    b(7.16, 5.44, 0, .77, 2.26, 2.28, GOLD)
    b(7.61, 5.44, 0, .32, 1.46, 1.56, WHITE)
    b(3.91, 8.32, 0, 1.72, 2.66, 1.94, NAVY)
    b(3.91, 9.72, 0, 2.76, 1.06, 2.73, CHERRY)
    for i in range(beat):
        b(3.92-i*1.63, 11.3+i*1.37, 0, 1.33+.8*i, 1.32+.39*i, 1.53+.6*i, WHITE)
    for x in (-4.41, .11, 4.49):
        wheel(b, x, 1.92, 1.92, 2.66, beat)
    b(0, 1.93+.61*sin(beat*2), 3.68, 9.63, .66, .49, GOLD)


def umbrella(b, beat):
    b(0, 6.94, 0, .61, 11.58, .63, NAVY)
    b(0, 1.79, 0, 1, 2.39, 1, WOOD)
    b(1.22, .68, 0, 2.98, 1.13, 1.04, WOOD)
    b(2.73, 1.31, 0, 1, 1.83, 1, WOOD)
    for j, width in enumerate((15, 13, 10, 6)):
        w = width/7
        for i, color in enumerate(RAINBOW):
            d = width*(1-.063*(i-3)**2)*.71
            b((i-3)*w, 8.53+j, 0, w+.02, 1.04, d, color)
            if not j:
                b((i-3)*w, 7.89, d*.5-.47, w*.73, 1.32, 1, color)
    b(0, 12.51, 0, 1, 1.4, 1, GOLD)
    for i in range(beat):
        x = (-6.4, 6.42, -3.82)[i]
        y = 6.36-(beat-i)*1.38
        b(x, y, 3.13, 1.27, 1.34, 1.17, BLUE)
        b(x, y+.95, 3.13, .57, .96, .55, GLASS)


def under(b, beat):
    # 躲在小木桌下的猫，桌脚作为固定的上下关系参照。
    b(0, 8.35, 0, 13, 1.48, 7.77, WOOD)
    b(0, 9.03, 0, 13.25, .51, 7.98, "#f0a551")
    for side in (-1, 1):
        for z in (-2.66, 2.66):
            b(side*5.32, 3.86, z, 1.33, 7.73, 1.36, COCOA)
    y = (3.87, 2.46, 3, 4.13)[beat]
    x = (0, -.85, .75, 0)[beat]
    b(x, 1.51, 1.47, 4.23, 3.02, 4.24, ORANGE)
    b(x, y, 1.81, 5.32, 3.91, 4.21, ORANGE)
    for side in (-1, 1):
        b(x+side*2, y+2.25, 2.23, 1.28, 1.58, 1.81, ORANGE)
        b(x+side*2, y+2.21, 3.21, .73, 1, .35, PINK)
        b(x+side*1.48, y+.25, 4.04, .86, .94, .37, INK)
        b(x+side*1.48, y+.28 if beat == 1 else .52,
          4.31, 1.44, 1.11, 1.38, WHITE)
    b(x, y-.77, 4.11, 2.14, 1.08, .54, WHITE)
    b(x, y-.29, 4.46, .71, .56, .4, CHERRY)


def up(b, beat):
    # 外描边和亮芯一起往上移，底下的短线保留运动参照。
    y = beat*1.43
    for z, color, extra in ((0, "#155ea5", 1), (.73, GOLD, 0)):
        b(0, y+3.91, z, 3.14+extra, 6.66+extra, 1.63, color)
        for i in range(5):
            b(0, y+7.38+i, z, 9.47-2*i+extra, 1.04+extra, 1.63, color)
    for i in range(beat):
        b(0, .59+i*1.34, .65, 3.2, .68, 1.41, BLUE)


def volcano(b, beat):
    for i in range(6):
        w = 14-i*1.69
        b(0, .7+i*1.4, 0, w, 1.42, w*.65, COCOA if i%2 else "#855043")
        b(0, .7+i*1.4, 0, w*.67, 1.42, w*.9, "#926252" if i%2 else "#75483b")
        if i:
            lava_x = (.1, .56, -.27, -.59, -.27, .63)[i]
            b(lava_x, 1+i*1.4, w*.46, 1.65, 1.89, 1.09, RED)
            b(lava_x+.11, 1.08+i*1.4, w*.46+.37, .72, 1.78, .54, ORANGE)
        if i >= 3:
            b(w*.51, 1+i*1.4, -.11, 1.17, 1.84, 1.58, RED)
    b(0, 8.48, 0, 5.84, .86, 4.48, RED)
    b(0, 8.96, 0, 4.32, .71, 3.29, GOLD)
    if beat:
        b(0, 9.2+beat*.66, 0, 1.87, 1.53+beat*1.34, 1.88, ORANGE)
        b(0, 9.6+beat*.65, .77, .85, 1.6+beat*1.17, .77, GOLD)
        for s in (-1, 1):
            b(s*1.67, 9.41+beat*.42, 0, .99, 1.67+beat, 1.12, RED, 0, 0, -s*34)
            b(s*(2.13+beat), 9.7+1.04*beat+s*.72, 0, 1.16, 1.16, 1.12, ORANGE, 0, 0, s*29)


def parcel(b, beat):
    # 箱面封条折到顶上。歌词 “X in a box” 里的 X 做在正面。
    b(0, 4.46, 0, 10.6, 8.93, 8.98, "#cd8040")
    b(0, 8.15, 0, 11.14, 2.19, 9.47, "#ec9e4c")
    b(0, 9.18, 0, 2.16, .42, 9.59, "#ffe5a8")
    b(0, 8.32, 0, 2.16, 1.94, 9.57, "#ffe5a8")
    b(0, 3.59, 4.53, 5.46, 5.39, .34, WHITE)
    for a in (-43, 43):
        b(0, 3.59, 4.78, 1.05, 5, .38, RED, 0, 0, a)
    if beat:
        x = (beat-2)*2.46
        b(x, 11.75, .65, 2.71, 2.31, 2.37, SKIN)
        b(x-.78, 10.19, 1.35, 1.07, 1.57, 1.16, SKIN)
        b(x, 13.17, .65, 2.91, .94, 2.51, BLUE)
        for side in (-1, 1):
            b(x+side*2.1, 10.23, 1.5, .45, 1.52, .42, GOLD, 0, 0, -side*45)


def xylophone(box, beat):
    b = tilted(box, -9, 0, 6.3)
    for side in (-1, 1):
        b(0, 6.47+side*2.56, -.55, 15.73, 1.12, 1.24, WOOD, -side*8)
    for i, c in enumerate(RAINBOW):
        x, h = (i-3)*2.16, 11-i*.91
        hit = beat and i == beat*2-1
        b(x, 6.47, .57 if hit else .86, 1.92, h, 1.32, c)
        for side in (-1, 1):
            b(x, 6.47+(2.56-x*.14)*side, 1.29 if hit else 1.56, .45, .45, .39, WHITE)
        if hit:
            rays(b, x, 6.47+h/2, .92, GOLD)
    x = (4.32, -4.32, 0, 4.32)[beat]
    y = 6.47 if beat else 9.11
    b(x, y, 2.35, 1.94, 1.94, 1.94, GOLD)
    b(x+2.4, y-2.4, 2.79, .62, 6.91, .62, COCOA, 45)


def xray(b, beat):
    b(0, 6.6, 0, 10.4, 13.2, .92, BLUE)
    b(0, 6.6, .52, 9.32, 12.23, .72, NAVY)
    # 逐行扫下，肋骨由浅蓝变亮，保持轮廓清晰。
    b(0, 6.89, .96, 1, 10.37, .44, GLASS)
    for side in (-1, 1):
        b(side*2.02, 10.94, 1.04, 3.76, .73, .69, ICE, 0, 0, side*13)
        b(side*3.98, 10.97, 1.04, 1.06, 1.17, .69, ICE)
        for i in range(5):
            y = 9.74-1.44*i
            c = WHITE if not beat or i < beat*2 else GLASS
            w = (2.28, 2.92, 3.28, 3.05, 2.74)[i]
            b(side*(.39+w*.5), y, 1.37, w, .71, .74, c, 0, 0, -side*10)
            b(side*(.21+w), y-.57, 1.21, .65, .9, .64, c)
        b(side*1.21, 2.43, 1.14, 2.02, .94, .71, ICE, 0, 0, side*22)
    if beat:
        b(0, 13.2-beat*3.9, 1.89, 9.34, .36, .42, MINT)


def yoyo(b, beat):
    y = (5.06, 7.83, 10.18, 3.54)[beat]
    b(0, (y+15)/2, 0, .39, 15-y, .38, NAVY)
    b(0, y, 0, 2.33, 2.33, 2.74, GOLD)
    for side in (-1, 1):
        for width, height in ((6.61, 3.56), (5.58, 5.58), (3.52, 6.62)):
            b(0, y, side*1.74, width, height, 1.89, RED)
        b(0, y, side*2.72, 4.39, 4.36, .39, CHERRY, 0, 0, 10+beat*30)
    sparkle(b, 0, y, 3.03, GOLD, 1.61)
    for side in (-1, 1):
        b(side*.63, 15.71, 0, .47, 1.72, .49, NAVY)
    b(0, 16.43, 0, 1.64, .42, .47, NAVY)


def zoo(b, beat):
    # 有爪印招牌的门，里面露出长颈鹿。左右两扇门随拍子打开。
    for side in (-1, 1):
        b(side*5.93, 5.06, .19, 1.91, 10.11, 2.26, WOOD)
        b(side*5.93, 1, .19, 2.35, 2, 2.69, "#dd9752")
        b(side*5.93, 10.33, .19, 2.35, 1.38, 2.69, TEAL)
        width = 4.16-(beat-1)*1.44 if beat else 3.48
        for i in range(4):
            x = side*(5.15-width*(i+.5)/4)
            z = 1+beat*(i+.5)*.32
            b(x, 2.41, z, width*.18, 4.49, .54, GREEN)
        for y in (1.12, 3.92):
            b(side*(5.15-width/2), y, 1+beat*.64, width+.19, .55, .69, TEAL,
              0, side*(beat*13), 0)
    b(0, 10.27, .14, 11.29, 2.19, 1.34, TEAL)
    b(0, 10.86, 1, 5.17, 3.84, 1.3, GOLD)
    b(0, 10.27, 1.74, 2.03, 1.41, .52, COCOA)
    for side in (-1, 0, 1):
        b(side*1.37, 11.97-.44*abs(side), 1.74, .87, .93, .56, COCOA)
    x, y = (0, -.34, .58, 0)[beat], 5.94+beat*.16
    b(x, 2.61, -.41, 2.77, 5.22, 2.64, GOLD)
    b(x, y, .44, 4.16, 3.33, 3.42, GOLD)
    b(x, y-.98, 2.29, 3.76, 1.67, 1.41, "#ffe5a8")
    for side in (-1, 1):
        b(x+side*1.21, y+.39, 2.21, .64, .74, .37, INK)
        b(x+side*.93, y-.86, 3.07, .43, .43, .39, COCOA)
        b(x+side*1.28, y+2.09, .39, .52, 1.08, .51, COCOA)
        b(x+side*2.41, y+1.03, .43, 1.37, .81, 1.09, GOLD, 0, 0, side*32)
        b(x+side*.91, 2.61+side*.76, .96, .94, 1.02, .34, WOOD)


def zipper(b, beat):
    y = (7.6, 4.19, 8.31, 12.52)[beat]
    for side in (-1, 1):
        for i in range(16):
            v = i*.85+.4
            spread = max(0, v-y)*.42
            b(side*(1.86+spread), v, 0, 2.74, .93, 1.15, BLUE)
            b(side*(.52+spread), v+side*.18, .61, 1.13, .47, .68, ICE)
    b(0, .64, .67, 2.34, 1.27, 1.11, STEEL)
    b(0, y, 1.05, 3.52, 2.42, 1.37, ORANGE)
    b(0, y, 1.83, 1.22, 1.57, 1.16, GOLD)
    b(0, y-1.77, 2.16, 2.03, 1.7, 1, GOLD)
    for side in (-1, 1):
        b(side*.86, y-3.02, 2.19, .57, 1.36, .98, GOLD)
    b(0, y-3.86, 2.19, 2.31, .67, .99, GOLD)


MODELS = {
    "house": house, "igloo": igloo, "jet": jet, "kite": kite, "key": key, "robot": robot,
    "sock": sock, "train": train, "umbrella": umbrella, "up": up, "under": under,
    "volcano": volcano, "box": parcel, "xylophone": xylophone, "x-ray": xray,
    "yo-yo": yoyo, "zoo": zoo, "zipper": zipper,
}


def object_model(box, word, beat):
    if word in ("ambulance", "car", "engine", "van"):
        vehicle(box, word, beat)
    elif word in ("guitar", "violin"):
        strings(box, word == "violin", beat)
    elif word in ("hat", "quiet", "queen"):
        person(box, word, beat)
    else:
        MODELS[word](box, beat)
