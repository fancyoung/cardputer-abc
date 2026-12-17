"""自然主题歌词卡。y 向上，z 正面，旋转单位为度。"""
from math import cos, radians, sin

INK = '#291f38'
WHITE = '#fffdf7'
GOLD = '#ffb314'
CREAM = '#fff795'
BLUE = '#1fa9f2'


def _pose(box, x, y, angle=0):
    """整只模型绕本地 z 轴转动，用于浮动、跃起和摆荡。"""
    c, s = cos(radians(angle)), sin(radians(angle))

    def place(u, v, z, w, h, d, color, rx=0, ry=0, rz=0):
        box(x + u*c - v*s, y + u*s + v*c, z, w, h, d, color, rx, ry, rz + angle)
    return place


def _eyes(b, y, z, gap=2, size=1, blink=0):
    for side in (-1, 1):
        x = side*gap
        if side == blink or blink == 2:
            b(x, y, z, 1.35*size, .46*size, .36, INK, rz=-10*side)
        else:
            b(x, y, z, 1.18*size, 1.75*size, .38, INK)
            b(x-.21*size, y+.37*size, z+.23, .49*size, .5*size, .14, WHITE)


def _smile(b, y, z):
    b(0, y, z, 1.16, .42, .25, INK)
    for side in (-1, 1):
        b(.71*side, y+.25, z, .39, .48, .25, INK)


def _spark(b, x, y, z, s, color=CREAM):
    b(x, y, z, s*.32, s, s*.28, color)
    b(x, y, z, s*.87, s*.32, s*.29, color)
    b(x, y, z+.13*s, s*.35, s*.35, s*.14, WHITE)


def _splash(b, beat, width, height=1):
    if beat:
        for side in (-1, 1):
            lift = (0, 2, 4, 2.8)[beat] + side*(beat-2)*1.1
            x = side*width
            b(x, 1.6, 1, 1.4, 3.2, 1.7, BLUE, rz=-27*side)
            b(x+side, 2.8, 1, 1.1, 1.1, 1.4, '#55e9ff')
            b(x+side*1.7, 3.2+lift*height, 1, 1.1, 1.6, 1.15, '#26cefb', rz=-24*side)
            b(x+side*1.2, 4.85+lift*height, 0, .75, .75, .75, BLUE)


def _ant(box, k):
    b = _pose(box, (0, -.8, .2, 1)[k], (4.3, 4.9, 4.6, 5.1)[k])
    # 三节躯干和交替迈步的两组三足。
    b(-5, .65, -.6, 5, 4.7, 4.5, '#92312c', rz=-12)
    b(-6, 2.6, -.6, 2, 1.05, 3.1, '#c34b31', rz=-12)
    b(-2.6, .25, 0, 2.3, 1.7, 1.8, '#55222d')
    b(-.5, 0, 0, 4.4, 3.7, 4, '#cf4929')
    for side in (-1, 1):
        for i in (-1, 0, 1):
            up = k and side == (1 if (k+i) % 2 else -1)
            x = -.5 + i*2.65
            y = (1.6 if up else 0) - (4.3, 4.9, 4.6, 5.1)[k]
            b(x-.49*i, -.8, 2.35*side, .79, .86, 2.65, '#6c2925', ry=i*side*26)
            b(x+.51*bool(up), (y-.63)/2, 3.35*side, .83, -.08-y, .85, '#512332', rz=25 if up else 0)
            b(x+.43+bool(up), y+.4, 3.35*side, 1.85, .8, 1.16, '#772627')
    b(3.65, 1.75, .8, 5.85, 5.6, 5.4, '#ef5933')
    b(4.1, -.23, 1.45, 4.45, 1.95, 4.15, '#ff8b45')
    face = _pose(b, 3.85, 1.75)
    _eyes(face, .3, 3.55, 1.45, .93)
    _smile(face, -1.36, 3.58)
    for side in (-1, 1):
        x = 3.85+side*1.7
        b(x, 5.55, .6, .51, 3.3, .52, '#562235', rz=-side*25)
        b(x+side*.8, 7.05, .65, 1.16, 1.12, 1.16, '#883437')


def _fish(box, k):
    b = _pose(box, (0, -.5, 0, .75)[k], (5, 6.2, 8.3, 6.6)[k], (0, 18, 6, -14)[k])
    orange, red = '#ff8723', '#ed4723'
    for side in (-1, 1):
        b(-7.1, side*1.5, 0, 4.45, 2.44, 2.25, red, rz=-side*34)
        b(-8.42, side*2.2, 0, 1.2, 3.23, 2.36, orange)
        b(.3, side*3.7, 0, 4, 1.75, 1.7, red, rz=side*11)
    b(-4.8, 0, 0, 3.3, 2.7, 2.8, orange)
    b(-2.7, 0, 0, 3.3, 5.6, 4.6, orange)
    b(1.3, 0, 0, 6.3, 7.3, 5.7, orange)
    b(4.8, 0, 0, 2.5, 5.2, 4.9, orange)
    b(1, -2.9, 0, 6.6, 1.6, 5.75, '#ffcf65')
    b(-1.65, 0, 0, 1.35, 7.48, 5.93, WHITE)
    b(-4, 0, 0, .92, 5.73, 4.8, WHITE)
    b(3.25, .8, 3, 2.28, 2.52, .45, WHITE)
    b(3.5, .72, 3.3, 1.42, 1.76, .3, INK)
    b(3.25, 1.04, 3.53, .55, .55, .16, WHITE)
    b(6.1, -.79, 0, 1.05, 1.22, 2.85, '#fb573e')
    b(.28, -.88, 3.1, 3.15, 1.65, 1.12, red, rz=(13, 33, -16, 24)[k])
    _splash(box, k, 6.3, .48)


def _insect(box, k):
    b = _pose(box, (0, -1.1, 1.1, -.3)[k], (5.6, 6.9, 6, 8)[k], (0, 9, -10, 4)[k])
    # 展翅的瓢虫。鞘翅和斑点绕肩部一起转。
    b(0, -.8, 0, 4.6, 6, 3.5, INK)
    for side in (-1, 1):
        for i in range(3):
            b(2.9*side, -.3-i*1.48, .1, 2.5, .59, .68, INK, rz=-side*(i*14))
        wing = _pose(b, side*.67, 1.7, side*(24, 63, 38, 79)[k])
        wing(side*1.4, -2.85, 1.7, 3.85, 6.4, 1.87, '#e5253c')
        wing(side*1.4, -6.23, 1.7, 2.37, 1.11, 1.56, '#f64632')
        for x, y in ((1, -1.77), (2.34, -3.52), (.82, -4.86)):
            wing(side*x, y, 2.7, 1.17, 1.17, .23, INK)
        b(side*1.65, 5.6, 1.15, .5, 2.83, .5, INK, rz=-side*27)
        b(side*2.3, 6.96, 1.15, 1.1, 1.1, 1.1, GOLD)
    b(0, 3.1, 1.4, 5.45, 4.49, 4.65, '#31233d')
    for side in (-1, 1):
        b(1.42*side, 3.35, 3.77, 1.86, 2.18, .42, WHITE)
    _eyes(b, 3.39, 4.08, 1.29, .84)
    b(0, 1.81, 3.84, 1.29, .53, .51, '#ff817a')


def _jellyfish(box, k):
    b = _pose(box, 0, (7, 7.8, 7.3, 8.3)[k], (0, 9, -10, 5)[k])
    b(0, 2.3, 0, 10.2, 4.85, 7.8, '#ed65c4')
    b(0, 5.25, 0, 7.92, 1.62, 6.2, '#fc8bcf')
    b(0, 6.34, 0, 5.46, .97, 4.4, '#ffb5e0')
    b(0, .06, 0, 11.9, 1.36, 8.93, '#bf54d4')
    for i in range(-2, 3):
        x = i*2.29
        b(x, -.57, 0, 1.75, 1.3, 8.19, '#f69ae1')
        for j in range(4 if i % 2 == 0 else 3):
            dx = sin(i+j*1.38+k*2.44)
            b(x+.72*dx, -1.35-j*1.47, 1.95 if i % 2 else .73,
              1.19, 1.83, 1.24, ('#b850ce', '#ed81ca')[j % 2],
              rz=24*cos(i+j*1.38+k*2.44))
    _eyes(b, 3, 4, 2.49)
    _smile(b, 1.46, 4.05)
    b(-2.68, 5.27, 3.11, 1.82, .79, .28, WHITE)


def _leaf(box, k):
    b = _pose(box, (0, -1, 1.3, -.5)[k], (7, 9, 8.5, 7.35)[k], (-24, 16, -48, 33)[k])
    b(0, -4.8, 0, 1, 4.71, 1, '#918032')
    for i, half in enumerate((1.7, 3, 4, 4.5, 4.5, 4, 3.2, 2.35, 1.5, .68)):
        for side in (-1, 1):
            b(side*half*.5, -3.6+i*1.17, 0, half, 1.18, 1.5,
              '#87da31' if side < 0 else '#29ab51')
    b(0, .12, .82, .68, 10.87, .44, '#e2f565')
    for side in (-1, 1):
        for y, length in ((-2.43, 3.5), (-.05, 3.43), (2.3, 2.4)):
            b(side*length*.4, y+.31*length, .84, length, .47, .33, '#c2f65a', rz=side*37)


def _moon(box, k):
    # 两条阶梯曲线之间的月牙。
    b = _pose(box, 0, 6.94, (0, -5, 6, -9)[k])
    rows = ((-3, 3.7), (-4.45, 5.25), (-5.45, 2.55), (-6, .22),
            (-6.4, -1.35), (-6.7, -2.21), (-6.7, -2.21))
    for side in (-1, 1):
        for i, (a, c) in enumerate(rows):
            b((a+c)/2, side*(6.5-i), 0, c-a, 1.02, 2.62, ('#ffd446', '#ffe857', '#fff998', '#ffe45e')[k])
    b(-5.2, 1.68, 1.38, 1.04, .47, .23, '#a96727', rz=-17)
    b(-4.21, 1.68, 1.38, 1.04, .47, .23, '#a96727', rz=17)
    b(-4.9, .55, 1.38, 1.68, .74, .23, '#ff9c59')
    _spark(b, 2.96, .11, 0, (2.5, 3.7, 4.8, 3.3)[k], GOLD)
    if k:
        _spark(b, 5.77, (0, -2.2, 2.3, 1.3)[k], 0, 1.91, WHITE)


def _nose(box, k):
    # 用脸部特写帮助辨认鼻子，吸气时鼻翼张开，小花靠近。
    b = _pose(box, 1, 6.7, (0, -4, 2, -6)[k])
    b(0, 0, -1, 11.4, 10.6, 7.8, '#ffca8b')
    b(0, 5.1, -1, 11.9, 2.3, 8.2, '#58302e')
    b(-3.26, 3.5, 2.73, 4.1, 1.49, 1.12, '#58302e')
    for s in (-1, 1):
        b(s*5.4, 2.35, -.2, 1.06, 4.7, 6.84, '#58302e')
        b(s*5.9, -.65, .38, 1.63, 2.89, 2.5, '#ffac77')
        b(s*3.96, -1.54, 2.99, 1.86, .95, .46, '#ff9572')
        b(s*(2.1+.14*k), -.98, 3.85, 1.34, 1.76, 2.1, '#ff8c5e')
        b(s*(1.76+.13*k), -1.49, 4.93, 1.01, .65, .32, '#782925', rz=-16*s)
        if k:
            b(s*1.83-.32, -2.83, 5.77, .38, 1.25, .46, '#43cafc', rz=-31)
    _eyes(b, 1.39, 3.02, gap=3.3, size=1.13, blink=2 if k in (1,3) else 0)
    b(0, -.14, 4.44, 3.65, 3.49, 3.45, '#ff885c')
    b(-.51, .7, 6.22, 1.32, .56, .28, '#ffd897')
    _smile(b, -3.42, 3.07)
    x, y = (-4.1,-2.2,-3.2,-1.7)[k], (2.8,4.5,3.6,4.72)[k]
    box(x-.5, y-1.9, 6.9, .56, 3.54, .71, '#3ab05e', rz=-17)
    for i, j in ((-1, 0), (1, 0), (0, -1), (0, 1)):
        box(x+i, y+j, 6.9, 1.25, 1.25, 1.35, '#ff3874')
    box(x, y, 7.58, 1.4, 1.4, 1, GOLD)


def _nest(box, k):
    for i, (r, h) in enumerate(((4.2, 1), (5.14, 2.42), (5.96, 3.89), (6.28, 5.25))):
        for j in range(10):
            a = j*36 + i*11
            box(sin(radians(a))*r, h, cos(radians(a))*r, r*.74, 1.8, 1.48,
                ('#b6672b', '#edab4d', '#9d5425', '#da8b37')[(i+j)%4], ry=a)
    for side in (-1, 1):
        box(side*3.64, 6, 1.4, 3.27, 3.9, 3.52, '#d5f8ee', rz=-side*13)
        box(side*3.25, 7.97, 1.42, 2.6, 1.17, 2.42, '#ebfff6')
        box(side*5, 4.23, 4.32, 3.15, .73, 1.11, '#f8cb70', rz=side*27)
    b = _pose(box, 0, (8, 9.36, 8.63, 9.72)[k], (0, 8, -11, 3)[k])
    b(0, -2.8, -.5, 4.44, 4.44, 4.56, GOLD)
    b(0, .4, 0, 5.6, 4.65, 5, '#ffe455')
    b(-.3, 3.11, -.21, .88, 1.5, 1.21, GOLD, rz=26)
    _eyes(b, 1.03, 2.55, 1.63, .86)
    for side in (-1, 1):
        b(0, -.69+side*(.37, .78, .61, .87)[k], 3.04, 1.91, .68, 1.47, '#ff7626', rx=-15*side if k else 0)
    if k:
        for i in (-1, 1):
            b(4.66, .29+i, 1, 2.12, .53, .63, '#ff9d11', rz=i*24)


def _octopus(box, k):
    coral = '#f34b56'
    b = _pose(box, 0, (7.2, 7.73, 7.5, 8)[k])
    b(0, 1.1, 0, 9.49, 7.54, 8.4, coral)
    b(0, 5.43, 0, 7.13, 1.51, 6.43, '#fd6268')
    b(0, -2.84, 0, 7.2, 2, 6.71, '#da3654')
    _eyes(b, 1.31, 4.28, 2.49, 1.12)
    _smile(b, -.47, 4.28)
    for j in range(8):
        a = j*45+17
        x, z = sin(radians(a)), cos(radians(a))
        lift = (0, 2.5, 2, 3.2)[k] if (j+k)%2 == 0 else 0
        for i, (r, y) in enumerate(((3.5, -4.1), (4.8, -5.49), (6.42, -5.45), (7.45, -4.18))):
            b(r*x, y+lift*max(0, i-1)*.54, r*z, 2.04, 2.35, 2.41, coral, ry=a)
        b(x*7.45, -2.96+lift*1.08, z*7.45, 1.56, .51, 1.46, '#ffb49b', ry=a)


def _rainbow(box, k):
    b = _pose(box, 0, 1.96)
    colors = ('#9c50e9', '#2474ed', '#16c888', '#ffdf39', '#ff8933', '#ff4545')
    # 半圆拱桥的每一层都是一个色带，按列拼接避免透缝。
    for i in range(-10, 11):
        for j in range(6):
            r = 5+j
            if abs(i) > r:
                continue
            lo = round((max(0, (r-.5)**2 - i*i))**.5)
            hi = round(((r+.5)**2 - i*i)**.5)
            if hi > lo:
                b(i, (hi+lo)*.56, 0, 1, 1.12*(hi-lo), 2.6, colors[j])
    for side in (-1, 1):
        b(side*7.55, 0, 0, 7.49, 3.46, 5.13, '#d3f2ff')
        b(side*7.95, 1.73, .31, 4.32, 2.18, 3.29, WHITE)
        b(side*6.5, .53, 2.27, 3.61, 1.57, 1.8, WHITE)
    if k:
        _spark(b, (-6, -5.46, 0, 5.46)[k], (0, 10.33, 12.2, 10.33)[k], 2.18, 4)
        _spark(b, (0, -8.64, 3.74, 8.64)[k], (0, 8.4, 11.27, 8.4)[k], 2.3, 2)


def _sun(box, k):
    b = _pose(box, 0, 8.4)
    b(0, 0, 0, 9.46, 9.46, 4.88, '#ffb620')
    b(0, 0, 1.61, 8.64, 8.64, 2.26, ('#ffdf30', '#ffef47', '#fff16a', '#fffa85')[k])
    for i in range(12):
        a = i*30+k*6
        r = (6.15, 6.72, 7.5, 6.89)[k]
        b(r*sin(radians(a)), r*cos(radians(a)), 0, 1.15, (1.6, 2.46, 3.21, 2.8)[k],
          1.61, GOLD if i%2 == 0 else '#ff8021', rz=-a)
    _eyes(b, .57, 2.86, 2.15, 1.14)
    _smile(b, -1.55, 2.8)
    for side in (-1, 1):
        b(side*3, -.87, 2.83, 1.39, .73, .29, '#ff8543')


def _star(box, k):
    b = _pose(box, 0, (7, 7.46, 7.7, 7.34)[k], (0, -10, 9, -6)[k])
    for i, width in enumerate((1, 3, 3, 5, 5, 15, 13, 11, 9, 9, 9, 11, 11, 11)):
        y = 7-i
        gap = (0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 3, 5, 8)[i]
        color = ('#ffce2d', '#ffea50', '#fff58d', '#ffea4b')[k]
        if gap:
            for side in (-1, 1):
                b(side*(width+gap)*.25, y, 0, (width-gap)*.5, 1.01, 3, color)
        else:
            b(0, y, 0, width, 1.01, 3, color)
    _eyes(b, -.19, 1.59, 2.18, 1.16, (0, -1, 2, 1)[k])
    _smile(b, -1.79, 1.57)
    if k:
        _spark(b, (-1, -5.1, 4.3, 5.67)[k], 4.88, 0, 2.86, WHITE)


def _water(box, k):
    b = _pose(box, 0, (1, 2.25, 3.32, 1.34)[k])
    for y, r, h, color in ((.58, 2.9, 1.19, '#1673df'), (1.82, 4, 1.34, '#188fee'),
                           (3.73, 4.8, 2.54, '#188fee'), (6.16, 4, 2.37, BLUE),
                           (8.22, 2.96, 1.83, '#24bcff'), (10.03, 1.74, 1.88, '#34ccff'),
                           (11.68, .71, 1.48, '#5cdfff')):
        b(0, y, 0, r*2, h, 1.67*r, color)
    b(-2.58, 6.25, 3.37, 1.12, 1.83, .36, WHITE)
    b(-1.64, 8.39, 2.45, .95, 1.06, .36, '#beffff')
    b(-3.23, 4.28, 4.1, .93, .75, .33, '#bdfeff')
    _splash(box, k, 5.23)
    box(0, .48, 0, (10, 12, 11, 14)[k], .95, 5.7, '#35c9ff')


def _yellow(box, k):
    b = _pose(box, 0, (5, 5.74, 6.25, 5.94)[k], (0, 5, -7, 2)[k])
    b(0, 0, 0, 10, 10, 10, ('#ffdc00', '#ffea0c', '#fff23b', '#ffeb0a')[k])
    b(-3.47, 2.1, 5.05, .84, 3.61, .24, '#fff68c')
    b(-2.13, 3.54, 5.05, 2, .74, .24, '#fff68c')
    if k:
        _spark(b, -5.26, (0, 4, 5.8, 3)[k], 5.42, 2.8, '#ffdc00')
        _spark(b, 5.67, (0, 2, 4, 5.4)[k], 4.8, 3.4, '#fff947')
        _spark(b, (-1, 2, -1, 1)[k], 6.42, 2, 2, '#ffda06')


_MODELS = {
    'ant': _ant, 'fish': _fish, 'insect': _insect, 'jellyfish': _jellyfish,
    'leaf': _leaf, 'moon': _moon, 'nose': _nose, 'nest': _nest, 'octopus': _octopus,
    'rainbow': _rainbow, 'sun': _sun, 'star': _star, 'water': _water, 'yellow': _yellow,
}


def nature(box, word, beat):
    _MODELS[word](box, beat)
