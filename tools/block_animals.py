"""Small articulated voxel animals for the sung ABC vocabulary."""

from math import asin, atan2, cos, degrees, hypot, radians, sin

INK = '#291e32'
MILK = '#fff0ce'
PINK = '#ff8a8b'
SIDES = (-1, 1)


def _profile(box, angle):
    """Turn a long animal slightly sideways to reveal its tail and back."""
    c, s = cos(radians(angle)), sin(radians(angle))

    def turned(x, y, z, w, h, d, color, rx=0, ry=0, rz=0):
        if rz:
            a, b = cos(radians(rz)), sin(radians(rz))
            rx += degrees(atan2(s*b, c))
            ry += degrees(asin(s*a))
            rz = degrees(atan2(b, c*a))
        else:
            ry += angle
        box(c*x+s*z, y, c*z-s*x, w, h, d, color, rx, ry, rz)
    return turned


def _joint(box, x, y, z, pitch=0, roll=0):
    """Rotate around a shoulder, neck or hip. Local +z points towards the nose."""
    c, s = cos(radians(pitch)), sin(radians(pitch))
    a, b = cos(radians(roll)), sin(radians(roll))

    def part(u, v, t, w, h, d, color, rx=0, ry=0, rz=0):
        v, t = c*v - s*t, s*v + c*t
        box(x + a*u - b*v, y + b*u + a*v, z + t, w, h, d, color, pitch+rx, ry, roll+rz)
    return part


def _eyes(head, x, y, z, size=1.15, closed=False):
    for side in SIDES:
        if closed:
            head(x*side, y, z, size*1.12, .34, .24, INK, rz=side*14)
        else:
            head(x*side, y, z, size, size*1.22, .22, INK)
            head(x*side-.16*size, y+.28*size, z+.13, .42*size, .4*size, .1, '#ffffff')


def _mouth(head, y, z, opening, width=2):
    h = .27 + opening
    head(0, y-h/2, z, width, h, .32, '#642439')
    if opening > .4:
        head(0, y-h*.8, z+.16, width*.68, h*.42, .34, '#fc606f')


def _legs(body, x, z, h, w, coat, paw, stride=0):
    for i in SIDES:
        for j in SIDES:
            swing = stride*i*j
            a = radians(swing)
            # Keep the lowest corner of each swinging paw on the floor.
            joint = h*cos(a) + .16*sin(a) + (w+.42)*.5*abs(sin(a))
            leg = _joint(body, x*i, joint, j*z, swing)
            leg(0, -h*.4, 0, w, h*.9, w, coat)
            leg(0, -h*.85, .16, w+.18, h*.3, w+.42, paw)


def _ears(head, span, y, color, lining, tilt=0):
    for side in SIDES:
        ear = _joint(head, side*span, y, 0, roll=-side*tilt)
        ear(0, 1.04, 0, 2.11, 2.32, 1.71, color)
        ear(side*.28, 2.58, 0, 1.35, 1.12, 1.5, color)
        ear(0, 1.33, .86, 1.12, 1.49, .18, lining)


def _drops(body, beat):
    if not beat:
        return
    for i in SIDES:
        for j in range(3):
            x = 4.81 + j + .48*beat
            y = 4.36 + (0, 2.3, 4.42, 1.29)[beat] + (0, 1.3, -.26)[j]
            body(i*x, y, 3-.18*j, .86, 1.52-.18*j, .87, '#12aeff', rz=-i*25)


def _mammal(body, word, beat):
    # Profile, ears, muzzle, markings and tail distinguish each silhouette.
    coat, dark, bib = {
        'dog':   ('#f1a349', '#8c4329', MILK),
        'cat':   ('#ffb045', '#c45323', MILK),
        'wolf':  ('#8495b8', '#48557a', '#f5faff'),
        'tiger': ('#ff8d17', '#352238', MILK),
        'fox':   ('#f46d1b', '#47253a', MILK),
        'lion':  ('#ffbb3d', '#b64319', '#fff1af'),
        'pig':   ('#ff97aa', '#bd465d', '#ffcbbb'),
        'goat':  ('#ffefd2', '#75442b', '#e8c499'),
    }[word]
    feline = word in ('cat', 'tiger', 'lion')
    run = word == 'fox'
    paws = dark if word in ('fox', 'goat', 'pig') else bib
    snarling = word in ('wolf', 'lion', 'tiger')
    stride = (0, 34, -27, 43)[beat] if run else 0
    if beat and word in ('dog', 'cat', 'tiger'):
        stride = (0, -12, 14, -22)[beat]
    _legs(body, 1.78, 2.35, 3.5, 1.82, coat, paws, stride)
    body(0, 5, 0, 5.6, 4.45, 7.5, coat)
    body(0, 4.47, 3.55, 3.6, 3.2, 1.1, bib)
    if word == 'dog':
        body(0, 6.55, 3.2, 5.1, 1, 3.6, '#008b9a')
        body(0, 5.83, 5.05, 1.3, 1.45, .5, '#ffd12e')
    if word == 'tiger':
        for k in (-2.5, -.3, 1.9):
            body(0, 6.22, k, 5.78, 2.16, .97, dark)
    if word == 'pig':
        body(0, 5.8, -4.2, 1, .82, 1.7, coat)
        body(.7, 6.26, -4.85, 1.75, 1.55, .69, '#ed6787')
        body(.67, 6.3, -5.2, .68, .54, .15, bib)
    elif word == 'goat':
        body(0, 7, -3.94, 1.68, 2.12, 1.42, bib, rx=-30)
    else:
        bush = word in ('fox', 'wolf')
        tail = _joint(body, .8, 5.55, -3.05, (30, 48, 18, 57)[beat] if run else (53, 39, 70, 45)[beat])
        w = 3.15 if bush else 1.23
        length = 6.1 if bush else 4.8
        tail(0, 0, -length*.5, w, w, length, coat)
        tail(0, 0, -length-.7, w+.25, w+.3, 2.15, bib if bush or word == 'dog' else dark)
        if word in ('tiger', 'cat'):
            for k in (1.6, 3.5):
                tail(0, 0, -k, w+.12, w+.12, .77, dark)

    pitch = (0, -12, -6, -18)[beat]
    if run:
        pitch = (0, 6, -6, 2)[beat]
    if word == 'wolf':
        pitch = (0, -19, -28, -34)[beat]
    head = _joint(body, 0, 8.4+(0, .52, .23, .85)[beat], 3.8, pitch)
    if word == 'lion':
        for i in SIDES:
            head(4.42*i, 0, -.8, 2.6, 5.7, 4.8, dark)
            head(0, 3.43*i, -1, 6.7, 2.49, 4.7, dark)
            for j in SIDES:
                head(3.56*i, 2.78*j, -.46, 2.59, 2.54, 4.61, '#d85815')
        head(0, 0, -.8, 8.13, 7.6, 4.6, '#de641b')
    head(0, 0, 0, 7.2, 5.85, 5.9, coat)
    if word == 'goat':
        for i in SIDES:
            head(i*1.98, 4, -.5, 1.22, 3, 1.32, dark, rx=-23)
            head(i*4, 1.5, 0, 2.8, 1.26, 1.8, bib, rz=i*15)
        head(0, -3.75, 2.5, 1.8, 2.54, 1.36, bib)
    elif word == 'dog':
        head(-1.95, .8, 2.98, 2.85, 3.7, .22, '#b45827')
        for i in SIDES:
            head(i*3.94, .85, .1, 1.88, 4.72, 3.64, dark, rz=8*i*(1+beat))
    elif word in ('lion', 'tiger'):
        for i in SIDES:
            ear_z = 2.08 if word == 'lion' else .06
            head(i*2.78, 3.24, ear_z, 2.12, 2, 1.6, coat)
            head(i*2.78, 3.24, ear_z+.83, 1.15, 1.16, .16, dark)
    else:
        _ears(head, 2.46, 1.74 if word == 'pig' else 2.35, coat,
              dark if word in ('pig', 'fox') else PINK, 25 if word == 'pig' else 6)
    if word in ('cat', 'tiger'):
        for i in (-1, 0, 1):
            head(i*1.47, 2.36, 2.97, .77, 1.51 if not i else 1.08, .22, dark)
        for i in SIDES:
            for j in (-1, 1):
                head(i*3.6, j*.86, 1.58, .23, .7, 2.8, dark, rx=j*6)
    if word in ('fox', 'wolf'):
        for i in SIDES:
            head(i*2.46, -1.5, 2.51, 2.6, 2.0, 1.24, bib)
            head(i*2.58, -1, 1.81, 3, 1.58, 1.35, bib)
    _eyes(head, 2.1, .54, 3.16, 1.22, word == 'cat' and beat == 2)
    opening = (0, .7, .98, 1.27)[beat] * (1.45 if snarling else 1)
    if word == 'pig':
        head(0, -.72, 3.56, 3.48, 2.04, 1.66, '#ff6486')
        for i in SIDES:
            head(.84*i, -.68, 4.43, .69, 1.02, .2, '#982e4e')
        _mouth(head, -1.64, 3.32, opening, 1.65)
    else:
        snout = 3.41 if feline else 4.0
        head(0, -.88, snout, 3.67, 1.34, 2*(snout-2.78), bib)
        front = 2*snout-2.78
        head(0, -.39, front+.15, 1.54, .95, .65, '#e04a63' if word == 'cat' else INK)
        if not run:
            _mouth(head, -1.47, front-.25, opening, 2.4 if snarling else 1.85)
            head(0, -2.04-opening, snout-.1, 2.62, .82, 2*(snout-2.75), bib)
            if snarling and beat:
                for i in SIDES:
                    head(.94*i, -1.69, front-.06, .48, .73, .45, '#fff9ed')
        if word == 'cat':
            for i in SIDES:
                for j in SIDES:
                    head(i*2.98, -1.34+j*.5, 3.22, 2.52, .24, .28, dark, rz=11*i*j)


def _hoofed(body, word, beat):
    zebra = word == 'zebra'
    coat, mane, muzzle = ('#fffcf1', '#2a2434', '#675265') if zebra else ('#c56a34', '#5c2c21', '#ffb673')
    _legs(body, 1.76, 2.8, 4.9, 1.65, coat, mane, (0, -18, 24, -31)[beat] if not zebra else 0)
    body(0, 6.3, 0, 5.4, 4.53, 8.8, coat)
    body(0, 8.6, 3.16, 3.3, 6.6, 3.66, coat, rx=18)
    body(0, 9.75, 1.4, 1.9, 5.85, 1.77, mane, rx=18)
    body(0, 5.88, -4.71, 1.94, 5.75, 1.88, mane, rx=17+beat*6)
    head = _joint(body, 0, 11.15, 4.63, (3, -6, -10, -4)[beat] if zebra else (6, -8, -17, -21)[beat])
    head(0, 0, 0, 5.23, 4.76, 5.4, coat)
    head(0, -.8, 3, 4.75, 2.33, 3.18, muzzle)
    head(0, 2.28, .43, 2.32, 1.35, 4.68, mane)
    head(0, 1.74, 2.83, 1.03, 1.52, .31, mane if zebra else MILK)
    for i in SIDES:
        head(i*1.76, 3.05, -.62, 1.18, 2.76, 1.34, coat, rz=-i*9)
        head(i*1.2, -.63, 4.57, .74, .71, .31, INK)
    _eyes(head, 1.62, 1.39, 2.86, 1.17)
    _mouth(head, -1.8, 4.26, 0 if zebra else (0, .7, 1.2, 1.61)[beat], 2.84)
    if zebra:
        for j in range(5):
            col = '#fca314' if beat and j == 4-beat else mane
            body(0, 6.3, j*1.72-3.43, 5.53, 4.61, .82, col)
        for i in SIDES:
            for j in (-1, 1):
                body(i*1.76, 2.71, j*2.8, 1.81, .82, 1.79, mane)
                head(i*2.64, .37+j*.8, .35, .19, .8, 4.27, mane, rx=j*12)


def _upright(body, word, beat):
    # A round-eared bear, a long-tailed monkey, a splashing otter and two hoppers.
    bear, monkey = word == 'bear', word == 'monkey'
    bunny, roo = word == 'rabbit', word == 'kangaroo'
    otter = word == 'otter'
    coat, accent = {
        'bear': ('#ac5629', '#ffd090'), 'monkey': ('#86432a', '#ffcc8b'),
        'otter': ('#97532b', '#ffe0af'), 'rabbit': ('#fcfaf2', '#ff9daa'),
        'kangaroo': ('#d77a33', '#ffe1a8'),
    }[word]
    bib = '#ffdbc6' if bunny else accent
    body(0, 5, 0, 5.68, 6.33, 4.35, coat)
    body(0, 4.57, 2.17, 4.25, 4.47, .53, bib)
    if roo:
        body(0, 4.14, 2.48, 4.69, 2.51, 1.11, '#f59b43')
        body(0, 5.39, 2.56, 4.74, .52, 1.19, '#a95220')
        body(0, 2.27, -4.04, 2.56, 2.73, 6.25, coat, rx=-13)
        body(0, 1.14, -7.8, 1.52, 1.53, 3.62, coat, rx=-8)
    if monkey:
        body(.97, 4, -3.65, 1.32, 1.27, 4.96, coat)
        body(1.05, 5.58, -5.91, 1.39, 4.53, 1.43, coat)
        body(1.82, 7.49, -5.91, 2.92, 1.32, 1.42, coat)
        body(3.05, 6.79, -5.91, 1.22, 1.87, 1.42, coat)
    if bunny:
        body(0, 3, -2.85, 2.77, 2.9, 2.8, '#fff0df')
    if otter:
        body(1.39, 1.86, -3.67, 2.22, 1.95, 5.44, coat, rx=-13, ry=-28)
        _drops(body, beat)
    for i in SIDES:
        body(i*1.74, 2.12, -.1, 2.6, 3.36, 3.5, coat)
        foot = _joint(body, i*1.78, 1, .26, -beat*7 if bunny or roo else 0)
        foot(0, 0, 1.43, 2.42, 2, 5.2 if roo else 3.58, coat)
        foot(0, 0, 3.92 if roo else 3.16, 1.59, 1.04, .18, accent)
        if bear:
            # Spread paws, reach forwards, then wrap them across the belly.
            if beat in (2, 3):
                body(i*3.03, 6.09, 1.87, 1.95, 2.25, 4.48, coat)
                body(i*(2.55 if beat == 2 else 1.55), 6.06+i*.37, 3.77, 3.17, 2.05, 1.99, coat)
                continue
            angle = 103 if beat == 1 else 19
        elif monkey:
            angle = (14, 139 if i == -1 else 46, 139 if i == 1 else 46, 141)[beat]
        elif otter:
            angle = (17, 66, 105, 45)[beat]
        else:
            angle = (6, 17, 30, 24)[beat]
        arm = _joint(body, 2.63*i, 6.66, .95, -48 if bunny or roo else -13, i*angle)
        arm(0, -1.65, 0, 1.88, 3.82, 1.97, coat)
        arm(0, -3.3, .2, 1.94, 1.55, 2.11, bib if monkey else coat)
        if bear:
            arm(0, -3.28, 1.26, 1.07, .92, .2, accent)
    head = _joint(body, 0, 9.58, .8, (0, -7, -2, -11)[beat])
    head(0, 0, 0, 7.18, 5.67, 5.31, coat)
    for i in SIDES:
        if monkey:
            head(i*4.03, .28, 0, 2.63, 2.88, 1.96, coat)
            head(i*4.27, .29, 1, 1.42, 1.7, .25, bib)
            head(i*1.46, .2, 2.64, 3.28, 3.55, .49, bib)
        elif bunny or roo:
            h = 4.67 if bunny else 3.05
            ear = _joint(head, i*1.91, 2.36, 0, -beat*7, -i*((17 if bunny else 9) + 5*beat))
            ear(0, h/2, 0, 1.95, h, 1.33, coat)
            ear(0, h*.52, .68, 1.02, h*.73, .22, PINK)
        else:
            head(i*2.84, 3.03, 0, 2.65 if bear else 1.75, 2.65 if bear else 1.69, 1.64, coat)
            head(i*2.87, 3.13, .84, 1.39, 1.25, .23, accent)
    _eyes(head, 2.03, .57, 2.96 if monkey else 2.72, 1.27, bear and beat == 3)
    front = 4.84 if roo else 3.51
    head(0, -1.18, (2.57+front)/2, 4.06, 2.33, front-2.57, bib)
    if monkey:
        _mouth(head, -.84, 3.56, (0, .81, 1.1, 1.38)[beat], 2.25 if beat == 3 else 1.34)
    else:
        head(0, -.62, front+.1, 1.5, .93, .65, '#ef6270' if bunny else INK)
        head(0, -1.3, front+.06, .28, .77, .21, INK)
        if bunny:
            head(0, -1.85, front+.1, .98, .8, .32, '#ffffff')
        if otter:
            for i in SIDES:
                for j in SIDES:
                    head(i*2.33, -1.24+j*.34, 3.26, 2.36, .21, .27, INK, rz=i*j*8)


def _bird(body, word, beat):
    orange, gold = '#ff7d16', '#ffc127'
    if word == 'ostrich':
        feathers, skin = '#35273e', '#ffb583'
        body(0, 7.07, -.8, 6.25, 5.38, 6.46, feathers)
        body(0, 8.21, -3.84, 4.44, 2.17, 3.27, MILK, rx=23)
        for i in SIDES:
            body(i*1.55, 2.78, -.23, 1.02, 5.31, 1.13, skin)
            body(i*1.55, .53, .53, 1.57, 1.06, 2.91, orange)
            body(i*3.17, 7.34, -.84, 1.43, 3.13, 4.22, '#564763', rx=13)
            body(i*3.15, 6.22, -2.08, 1.45, 1.6, 2.55, MILK, rx=14)
        # Peck towards three points in front of the feet.
        y, z = ((13.2, 3.5), (3.9, 6.7), (3.51, 6), (3.59, 7.42))[beat]
        dy, dz = y-7.23, z-2.19
        body(0, 7.23+dy/2, 2.19+dz/2, 1.62, hypot(dy, dz)+1, 1.86, skin, rx=degrees(atan2(dz, dy)))
        body(0, 7.23, 2.02, 3.21, 3.29, 2.06, MILK)
        head = _joint(body, 0, y, z, (4, 47, 40, 42)[beat])
        head(0, 0, 0, 4.68, 3.84, 3.84, skin)
        head(0, 1.94, -.6, 2.38, .85, 1.94, feathers, rx=18)
        head(0, -.59, 2.66, 2.9, 1.36, 2.55, orange)
        _eyes(head, 1.28, .63, 2, 1.13)
        return
    penguin = word == 'penguin'
    coat = '#223454' if penguin else '#ffda29'
    for i in SIDES:
        raised = penguin and i == (0, 1, -1, 1)[beat]
        body(i*1.85, .73 + 1.16*raised, .96 + .86*raised, 2.82, 1.46, 3.84, orange)
    if penguin:
        lean = (0, 12, -14, 17)[beat]
        bird = _joint(body, 0, 1.18 + .12*bool(lean), 0, roll=lean)
        bird(0, 3.8, 0, 6.69, 7.94, 5.68, coat)
        bird(0, 3.74, 2.34, 5.12, 6.76, 1.36, '#f4f6ff')
        bird(0, 8.93, .22, 7.27, 5.93, 5.77, coat)
        for i in SIDES:
            wing = _joint(bird, i*3.18, 5.46, .16, roll=i*22+lean)
            wing(0, -2.11, 0, 1.48, 5.36, 2.47, '#324467')
            bird(i*1.35, 8.61, 3.15, 3.12, 3.65, .58, '#f4f6ff')
        _eyes(bird, 1.9, 8.99, 3.5)
        bird(0, 7.92, 3.93, 2.22, 1.42, 1.72, orange)
        return

    body(0, 3.92, -.44, 6.89, 5.64, 7.35, coat)
    body(0, 4.84, -4.08, 3.27, 2.14, 3.14, coat, rx=22)
    body(0, 3.75, 2.55, 4.98, 3.8, 1.77, '#fff2a0')
    for i in SIDES:
        wing = _joint(body, i*3.26, 5.47, .22, roll=i*(12 + 12*beat))
        wing(0, -1.22, -.96, 1.51, 3.55, 4.82, gold, rx=15)
    head = _joint(body, 0, 8.53, 1.71, (0, -10, -6, -16)[beat])
    head(0, 0, 0, 6.83, 5.95, 5.6, coat)
    head(0, 3.12, -.65, 2.03, 1.41, 1.53, gold, rx=-29)
    _eyes(head, 1.99, .67, 2.9, 1.27, beat == 3)
    gape = (.36 if word == 'quack' else 0, .97, .52, 1.48)[beat]
    head(0, -.66, 3.61, 4.48, .91, 2.78, orange)
    head(0, -1.2-gape/2, 3.55, 3.76, .32+gape, 2.37, '#74303e')
    head(0, -1.66-gape, 3.56, 4.21, .78, 2.64, '#f45813', rx=5*beat)
    if word == 'quack':
        for j in range(3):
            head(-4.63-.38*beat, 2.1*j-1.38, 3.92, 1.1+.32*beat, .55, .64, '#ff653e', rz=(1-j)*27)


def _big(body, word, beat):
    if word == 'elephant':
        coat, blue = '#86abe4', '#546fb4'
        _legs(body, 2.27, 2.41, 4.17, 2.26, coat, '#b4d7f3')
        body(0, 6.38, 0, 7.45, 6.17, 8.53, coat)
        head = _joint(body, 0, 8.05, 3.98, (0, -7, -3, -11)[beat])
        for i in SIDES:
            ear = _joint(head, i*3.17, .47, -.87, roll=-i*(6+beat*3))
            ear(i*1.73, 0, 0, 4.45, 7.68, 1.94, blue)
            ear(i*1.73, .27, .9, 3.13, 5.88, .71, '#ef9bad')
            head(i*2.09, -2.29, 3.18, 1.15, 2.47, 1.33, MILK, rx=-31)
        head(0, 0, 0, 7.33, 6.8, 5.99, coat)
        _eyes(head, 2.24, .49, 3.13, 1.35)
        # Three connected sections of the trunk curl upwards as it trumpets.
        chain = ((28, 4, -47), (78, 101, 136), (57, 91, 122), (89, 112, 142))[beat]
        y, z = -1, 3.13
        for j, a in enumerate(chain):
            dy, dz = -2.08*cos(radians(a)), 2.08*sin(radians(a))
            w = 2.48 - j*.27
            head(0, y+dy/2, z+dz/2, w, 2.69, w, coat, rx=-a)
            y, z = y+dy, z+dz
        head(0, y, z, 2.45, 1.16, 2.38, blue, rx=-a)
        if beat:
            for i in SIDES:
                head(.92*i, y+1.94, z+1.86, .62, 1.75, .64, '#ffac19', rx=42, rz=-i*23)
        return

    # A shaggy yak with a high shoulder, a fringe and broad upswept horns.
    coat, dark, gold = '#924629', '#55252a', '#c8703a'
    _legs(body, 2.29, 2.92, 3.82, 2.1, dark, INK)
    body(0, 6.13, 0, 7.41, 6.19, 9.13, coat)
    body(0, 9.11, 1.18, 6.64, 3.36, 5.11, dark)
    for i in SIDES:
        for j in range(5):
            hair = _joint(body, i*3.42, 7.98, j*1.78-3.46, (0, 17, -17, 9)[beat])
            hair(0, -2.74, 0, 1.15, 5.65+j%2, 1.79, (coat, dark, gold)[j%3])
    head = _joint(body, 0, 7.47, 4.61, (0, -7, 4, -13)[beat])
    head(0, 0, 0, 7.39, 6.15, 5.84, dark)
    for i in SIDES:
        head(i*4.27, 2.32, -.13, 3.82, 1.56, 1.77, MILK, rz=i*13)
        head(i*6.06, 3.75, -.12, 1.32, 3.3, 1.31, MILK, rz=-i*9)
        head(i*4.06, .71, 0, 2.28, 1.35, 1.52, gold, rz=i*18)
        head(i*1.09, -1.46, 4.09, .71, .53, .25, INK)
    head(0, -1.83, 3.12, 4.67, 2.37, 1.94, '#f4ad84')
    _eyes(head, 2.27, .31, 3.05, 1.23)
    for j in range(-2, 3):
        head(j*1.4, 2.67, 2.82, 1.52, 2.48+(j == 0), 1.18, coat if j%2 else gold, rz=(0, -22, 22, -12)[beat])


def _frog(body, beat):
    green = '#69d632'
    body(0, 3.7, 0, 7.15, 4.83, 5.58, green)
    body(0, 3.51, 2.36, 5.4, 4.35, 1.83, '#e2fa7d')
    body(0, 6.69, .65, 8.93, 4.32, 5.97, green)
    for i in SIDES:
        body(i*2.71, 8.61, 1.6, 3.51, 3.86, 3.6, green)
        body(i*2.71, 8.58, 3.43, 2.73, 3.07, .61, '#ffffff')
        body(i*3.23, 6.19, 3.68, 1.27, .73, .21, '#ff9170')
        body(i*3.83, 2.81, -1.2, 3.06, 3.93, 4.03, '#41ac32', rx=25+beat*12)
        leg = _joint(body, i*2.1, 4.35, 2.18, roll=i*(6 + 11*beat))
        leg(0, -1.83, 0, 1.51, 4.02, 1.6, green)
        leg(0, -3.72, .69, 2.4, 1.04, 2.16, green)
        body(i*4.13, .7, -.56-beat*.65, 2.95, 1.4, 4.21, '#41ac32')
    _eyes(body, 2.71, 8.66, 3.79, 1.75)
    _mouth(body, 6.14, 3.72, (0, .43, .88, 1.04)[beat], 3.53)


def _reptile(body, word, beat):
    if word == 'turtle':
        green = '#82cc43'
        _legs(body, 2.83, 2.38, 3.04, 2.43, green, '#4a9435', (0, 8, 15, 24)[beat])
        body(0, 3.06, -.7, 8.74, 1.85, 8.86, '#ffd463')
        body(0, 4.4, -.8, 9.47, 1.65, 9.63, '#15604a')
        body(0, 5.64, -.8, 8.19, 2.14, 8.42, '#77b83d')
        body(0, 6.96, -.8, 5.87, 1.26, 5.84, '#238453')
        for i in SIDES:
            for j in range(3):
                body(i*4.1, 5.63, j*2.73-3.51, .24, 1.67, 2.17, '#215f38')
        body(0, 4.89, 4.25+.48*beat, 5.97, 4.84, 4.8, green)
        _eyes(body, 1.74, 5.28, 6.71+.48*beat)
        _mouth(body, 4.16, 6.71+.48*beat, .1, 2.01)
        return

    dino = word == 'dinosaur'
    green = '#16b69a' if dino else ('#5ccd25', '#a1dd27', '#52d94e', '#12c666')[beat]
    yellow = '#ffda46'
    if dino:
        body(0, 5.56, 0, 5.81, 6.41, 5.83, green)
        body(0, 5.31, 2.46, 4.27, 5.45, 1.55, yellow)
        for i in SIDES:
            step = 1.46 if i == (0, -1, 1, 0)[beat] else 0
            body(i*2.54, 3.43+step, 0, 2.67, 4.87, 3.82, green)
            body(i*2.64, 1.14+step, 1.14+step, 2.76, 2.28, 4.34, green)
            for j in SIDES:
                body(i*2.64+j*.61, .61+step, 3.24+step, .81, 1.19, 1.13, MILK)
            body(i*3, 6.03, 2.31, 1.18, 1.32, 3.55, green, rx=-13*beat)
    else:
        _legs(body, 2.3, 2.22, 2.88, 2.02, green, '#389430')
        body(0, 4.12, 0, 5.99, 4.14, 8.42, green)
        body(0, 3.94, 3.29, 3.54, 4.17, 2.13, '#ffad29')
    tail = _joint(body, 0, 4.15, -2.46, (-12, -2, -15, 7)[beat])
    for j in range(3):
        w = 3.88-j*1.04
        tail(0, 0, -1.31-2.04*j, w, w, 3, green)
    for j in range(5):
        body(0, (9.42 if dino else 8.11)-.61*j, .71-j*1.39, 1.35, 4.36-.24*j, 1.16, '#ff8432' if dino else '#138f49', rx=-15)
    head = _joint(body, 0, (10.19 if dino else 6.87)+beat*.32, 3.37, (0, 6, -8, -24 if dino else -12)[beat])
    head(0, .18, 0, 6.93, 5.31, 5.38, green)
    head(0, -.6, 3.15, 6.65, 2.14, 3.68, green)
    for i in SIDES:
        head(i*1.92, 0, 4.99, .67, .47, .28, '#185436')
        if not dino:
            head(i*2.19, 1.34, 2.4, 2.86, 2.99, 1.74, yellow)
            head(i*3.45, -.17, .68, .36, 1.77, 1.91, '#e3fc6d')
    _eyes(head, 2.19, 1.37, 2.75 if dino else 3.34, 1.31)
    opening = 1.95 if dino and beat == 3 else .12
    _mouth(head, -1.59, 4.57, opening, 5.61)
    head(0, -2.24-opening, 2.66, 5.9, 1.07, 4.42, yellow)
    if dino:
        for i in (-2, 0, 2):
            head(i, -1.95, 4.83, .91, .81, .63, MILK)


def animal(box, word, beat):
    """Build one pose. Beats 1 to 3 are accents, 0 is the resting portrait."""
    x = y = 0
    if word in ('kangaroo', 'rabbit', 'frog'):
        y = (0, 2.1, 3.8, 2.88)[beat]
        if word == 'rabbit':
            x = (0, -.92, .88, -1.39)[beat]
    elif word == 'fox':
        x, y = (0, .65, -.17, -1.04)[beat], (0, .3, 1.29, .78)[beat]
    elif word == 'turtle':
        x = -.41*beat
    elif word == 'penguin':
        x = (0, -.67, .69, -.93)[beat]
    angle = {
        'kangaroo': -13, 'dinosaur': -12, 'iguana': -18, 'fox': -8,
        'zebra': -9, 'horse': -8, 'elephant': -15, 'turtle': -9, 'ostrich': -12,
    }.get(word, 0)
    body = _joint(_profile(box, angle) if angle else box, x, y, 0)
    if word in ('bear', 'kangaroo', 'rabbit', 'monkey', 'otter'):
        _upright(body, word, beat)
    elif word in ('goat', 'lion', 'wolf', 'fox', 'dog', 'cat', 'pig', 'tiger'):
        _mammal(body, word, beat)
    elif word in ('zebra', 'horse'):
        _hoofed(body, word, beat)
    elif word in ('quack', 'duck', 'ostrich', 'penguin'):
        _bird(body, word, beat)
    elif word in ('elephant', 'yak'):
        _big(body, word, beat)
    elif word == 'frog':
        _frog(body, beat)
    elif word in ('turtle', 'iguana', 'dinosaur'):
        _reptile(body, word, beat)
    else:
        raise ValueError(f'Unknown animal: {word}')
