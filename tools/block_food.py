"""Fruit, snacks, a drink, and the bouncy ball. All dimensions are model units."""
from math import cos, radians, sin


def food(box, word, beat):
    cream, dark = '#fff5cc', '#522937'
    leaf, red = '#68c737', '#ed3034'
    gold, yellow = '#ffaf14', '#ffdd2c'
    if word == 'apple':
        # Large, connected volumes. Each bite removes some peel and exposes the core.
        box(-1.8, 5.3, 0, 6.7, 8.5, 8.1, red)
        box(-1.8, 5.45, 0, 9, 6.3, 6.2, '#e62a36')
        box(-1.4, 5.85, 0, 6.2, 6.4, 8.5, '#fb3933')
        box(-2.6, 9.7, 0, 4.1, 1.8, 6.5, '#ff493a')
        box(-2.2, 1.1, 0, 4, 2.1, 6.2, '#c71e32')
        box(.15, 11.1, 0, 1.15, 5.1, 1.3, '#693321', rz=-10)
        box(2.5, 13.3, 0, 4.6, 1, 3.9, leaf, rz=21)
        box(4.7, 14.1, 0, 1.6, 1, 2.1, '#99da29', rz=21)
        box(-3, 8.15, 4.28, 1.45, .85, .2, '#ffb28a')
        box(-3.8, 7.1, 4.29, .7, 1.25, .18, '#ff826c')
        for row in range(3):
            if row < beat:
                box(1.55, 8.9-row*3.1, .1, 2.4, 3.05, 7.8, cream)
                box(3, 9.6-row*3.1, -.65, 1.1, 1.6, 4.7, '#ffdf86')
                if row == beat-1:
                    for i in range(3):
                        box(5.5+i*.93, 9.65-row*3.15-i%2*1.4, .35+i*.6, .67, .72, .7,
                            (cream, red, '#ffcb45')[i], rz=23*i)
            else:
                box(3, 8.85-row*3.1, 0, 4.6, 3.25, 8, '#ec2830')
                if row == 1:
                    box(5.6, 5.75, 0, 1.5, 3.5, 6.25, '#d2172a')
                if row == 2:
                    box(2.9, 1.15, 0, 3.95, 2.25, 6.2, '#d01c27')
    elif word in ('ball', 'lemon', 'egg'):
        # Stepped ellipsoids. The ball is a paneled toy with a contrasting equator.
        bounce = (0, 2.7, 4.1, 5.7)[beat] if word == 'ball' else 0
        for i, w in enumerate([3, 4.4, 5, 5, 4.4, 3]):
            height = 1.7 if word != 'egg' else 2
            if word == 'egg':
                w -= max(i-2, 0)*.45
            color = {'egg': '#fff4d5', 'lemon': yellow,
                     'ball': ('#115ba1', '#09a8e6', '#fff5dc', '#fff5dc', '#ff4934', '#ef292a')[i]}[word]
            y = height*(i+.5)+bounce
            for width, depth in [(2*w, 1.15*w), (1.15*w, 2*w), (1.68*w, 1.68*w)]:
                box(0, y, 0, width, height, depth, color)
        if word == 'egg':
            for i in range(beat*2):
                box(.85*(i%2)-.7, 10.8-i*1.4, (2.57,3.69,4.61,5,5,4.48)[i],
                    .53, 1.8, .67, dark, rz=(1 if i%2 else -1)*34)
            if beat == 3:
                box(1.9, 6, 5, 2.8, 2.4, 1.25, gold)
                box(1.9, 6, 5.5, 1.9, 3.2, .7, gold)
        elif word == 'lemon':
            box(0, 10.43, 0, 2.1, .93, 2, yellow)
            box(2.25, 11.2, 0, 4.2, .7, 2.9, leaf, rz=20)
            for s in [-1, 1]:
                if 0 < beat < 3:
                    for i in [-1, 1]:
                        box(s*2.1, 6.22+i*.35, 5.14, 1.5, .43, .45, dark, rz=i*s*30)
                else:
                    box(s*2.1, 6.1, 5.14, 1, 1.55, .48, dark)
                box(s*2.65, 4.4, 5.1, .99, .46, .36, '#ff9966')
            box(0, 4, 5.1, 1.35 if not beat else .85, (.47, 1, .66, 1.75)[beat], .6, dark)
            if beat:
                box(5, 8+beat*.5, 2.5, .85, 1.45, 1, '#29cbe6', rz=-20)
        else:
            box(0, 4.9+bounce, 5, 3.1, 2.3, .36, '#ffb917')
            box(0, 4.9+bounce, 5.1, 2.2, 3.1, .36, '#ffb917')
    elif word == 'banana':
        for i in range(11 - (2 if beat == 3 else 0)):
            peeled = i > 10-beat*3
            col = cream if peeled else ('#784525' if i in (0,10) else yellow)
            box(i-5, 1.6+.083*i*i, 0, 1.9, 2 if i in (0,10) else 3.3,
                1.9 if i in (0,10) else 3.1, col, rz=i*5)
        if beat:
            for s in [-1,1]:
                a=10-min(2,beat)*3
                for i in range(1, 5):
                    box(a-5+i*.82, 1.6+.083*a*a-i*i*.18, s*(1+i*.49),
                        1.4, 1.2, 1.15, gold if s < 0 else yellow, rz=-24)
    elif word in ('cookie','watermelon','pizza'):
        for i in range(10):
            x=i-4.5
            if beat and i>=10-(beat if word!='pizza' else max(0,beat-2))*2:
                continue
            if word=='pizza':
                y=12-i*.55
                h=1.3+i*.94
                box(x, 11-h/2, 0, 1, h, 2, '#f69e22')
                box(x, 11-h/2, 1.05, 1, h-.5, .37, '#ffda45')
                box(x, 11, 0, 1, 1.42, 2.5, '#b95727')
                if i in (3,5,7,8):
                    box(x, y-(1 if i==3 else 0), 1.36, 1.6, 1.5, .63, '#e63526')
                if beat and i in (4,7):
                    box(x, 11-h-beat*.44, 1, .63, 1.45*beat, .75, '#ffe455')
            elif word=='watermelon':
                h = 11-abs(x)*1.85
                box(x, h*.5+1.7, 0, 1, h, 3.2, '#ff454a')
                box(x, 1.45, 0, 1, .95, 3.35, '#d7f58a')
                box(x, .56, 0, 1, 1.12, 3.45, '#26924c' if i%2 else '#58bb32')
                for j in range(int((h-1)/3)):
                    box(x,3+j*2.6+i%2,1.63,.36,.76,.21,dark)
            else:
                h=(4,7,9,9,10,10,9,9,7,4)[i]
                box(x,5,0,1,h,2,'#df8f42')
                for j in range(int(h/3.5)):
                    if (i+j)%2:
                        box(x,6-h/2+j*3.7,1,.96,1.05,.53,'#6b3427',rz=-i*16)
    elif word == 'grapes':
        for i in range(4):
            for j in range(4-i):
                if j==3-i and i<beat:
                    continue
                box(2.8*(j-1.5+i*.5),10.4-i*2.95,.65*(j%2),2.95,2.95,3.3,
                    ['#6028b6','#923ddd','#b255dc'][(i+j)%3])
        box(0,12.4,0,.92,3,.98,'#67402c',rz=-18)
        box(2.45,13.55,0,4.5,.85,3.2,leaf,rz=14)
        if beat:
            for j in range(5):
                a=radians(72*j)
                box(6+1.6*cos(a)-beat,13.2-3*beat+1.6*sin(a),.2,.64,.64,.66,yellow,rz=18*j)
    elif word in ('jam','milk'):
        jam=word=='jam'
        color='#d22055' if jam else '#fffcef'
        level=8 if jam else 8-beat*1.7
        box(0,.48,0,8,.96,6.9,'#76bcdf')
        box(0,.95+level*.5,0,7.5,level,6.4,color)
        for s in (-1,1):
            box(s*3.92,5.2,0,.48,9,6.9,'#a5e4f7')
        box(0,9.6,0,8.6,.84,7.2,'#b2eaff')
        if jam:
            box(0,10.62,0,8.9,1.38,7.6,'#eb3245')
            for i in (-3,-1,1,3):
                box(i,10.65,3.8,1,1.29,.21,cream)
            box(0,5,3.21,6,4.5,.18,cream)
            box(0,4.8,3.5,2.85,2.1,.43,'#f62e49')
            box(0,3.8,3.5,1.7,.86,.43,'#f62e49')
            box(0,6.05,3.5,1.7,.68,.43,leaf)
            if beat:
                box(3,9-beat*.91,3.9,1.15,beat*1.92,.87,'#ec174d')
                box(3,9-beat*1.95,3.96,1.55,1.45,1.1,'#cd1a43')
        else:
            box(1.95,9.4,0,.83,8.5,.77,'#ee4756',rz=-14)
            for i in range(3):
                box(2.28+i*.35,10.6+i*1.3,0,.88,.6,.81,cream,rz=-14)
            box(-2.6,6.65,3.35,.55,4.65,.29,'#cbeeff')
    elif word == 'noodles':
        for i,w in enumerate((6,9,11,12)):
            box(0,.67+1.34*i,0,w,1.34,w*.74,('#285792','#f3fdff','#3493d0','#fbfaf0')[i])
        box(0,5.37,0,10.8,.38,7.7,'#d88331')
        for i in range(6):
            box(1.45*i-3.6,5.6,.15*(-1)**i,1,.6,5.1-i*.27,'#ffc737',ry=15)
        height=3+beat*1.55
        for i in range(3):
            box(i-1,5.6+height/2,.4,.64,height,.69,'#ffd549')
        for i in range(2):
            box(3.35,5.7+height,i*1.3,10,.55,.55,'#853c27',ry=i*5,rz=6)
    else:
        raise ValueError(word)
