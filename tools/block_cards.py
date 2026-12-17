"""Render bilingual song cards from original 3D box models."""
import subprocess
from functools import lru_cache
from pathlib import Path
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

from block_animals import animal
from block_food import food
from block_nature import nature

ROOT = Path(__file__).resolve().parent.parent
RENDER = ROOT / '.block-render'
VOCAB = """apple 苹果 ant 蚂蚁 ambulance 救护车
ball 球 banana 香蕉 bear 熊
cat 猫 car 汽车 cookie 曲奇饼
dog 狗 duck 鸭子 dinosaur 恐龙
elephant 大象 egg 鸡蛋 engine 消防车
fish 鱼 frog 青蛙 fox 狐狸
goat 山羊 grapes 葡萄 guitar 吉他
hat 帽子 horse 马 house 房子
igloo 冰屋 iguana 鬣蜥 insect 昆虫
jam 果酱 jet 喷气机 jellyfish 水母
kite 风筝 key 钥匙 kangaroo 袋鼠
lion 狮子 lemon 柠檬 leaf 树叶
moon 月亮 milk 牛奶 monkey 猴子
nose 鼻子 nest 鸟巢 noodles 面条
octopus 章鱼 otter 水獭 ostrich 鸵鸟
pig 猪 pizza 披萨 penguin 企鹅
queen 女王 quiet 安静 quack 嘎嘎叫
rabbit 兔子 robot 机器人 rainbow 彩虹
sun 太阳 star 星星 sock 袜子
tiger 老虎 train 火车 turtle 海龟
umbrella 雨伞 up 向上 under 在下面
van 面包车 violin 小提琴 volcano 火山
water 水 watermelon 西瓜 wolf 狼
box 盒子 xylophone 木琴 x-ray X光片
yo-yo 悠悠球 yellow 黄色 yak 牦牛
zebra 斑马 zoo 动物园 zipper 拉链"""
WORDS = dict(zip(VOCAB.split()[::2], VOCAB.split()[1::2]))
SONGS = {chr(65+i): row.split()[::2] for i, row in enumerate(VOCAB.splitlines())}
ANIMALS = 'bear cat dog duck dinosaur elephant frog fox goat horse iguana kangaroo lion monkey otter ostrich pig penguin rabbit tiger turtle wolf yak zebra quack'.split()
NATURE = 'ant fish insect jellyfish leaf moon nose nest octopus rainbow sun star water yellow'.split()
FOOD = 'apple ball banana cookie egg grapes jam lemon milk noodles pizza watermelon'.split()
OBJECTS = [w for w in WORDS if w not in ANIMALS + NATURE + FOOD]


def compile_renderer():
    source = Path(__file__).with_name('block_render.cpp')
    if not RENDER.exists() or source.stat().st_mtime > RENDER.stat().st_mtime:
        subprocess.run(['c++', '-O3', '-std=c++17', source, '-o', RENDER], check=True)


def sprites(word, w=1540, h=934):
    if word in ANIMALS:
        build = animal
    elif word in NATURE:
        build = nature
    elif word in FOOD:
        build = food
    else:
        from block_objects import object_model
        build = object_model
    lines = [f'{w} {h} 4']
    for beat in range(4):
        shapes = []

        def box(x, y, z, width, height, depth, color, rx=0, ry=0, rz=0):
            assert min(width, height, depth) > 0 and len(color) == 7, (word, color)
            shapes.append(f'{x} {y} {z} {width} {height} {depth} {color[1:]} {rx} {ry} {rz}')

        build(box, word, beat)
        lines.extend([str(len(shapes)), *shapes])
    raw = subprocess.check_output([RENDER], input=('\n'.join(lines)+'\n').encode())
    n = 4*w*h
    assert len(raw) == 4*n
    return [Image.frombytes('RGBA', (w,h), raw[i:i+n]) for i in range(0, len(raw), n)]

# 1360×720 overscan. 4:3 trims the sides to x=200..1160.
SIZES = {'adv': (240,135), 'zero': (320,170), 'tab5': (1280,720), 'faces': (320,240)}
LATIN = '/System/Library/Fonts/Supplemental/Arial Rounded Bold.ttf'
CJK = '/System/Library/Fonts/STHeiti Medium.ttc'


@lru_cache(maxsize=8)
def landscape(theme):
    """Decorative voxel landscape, drawn separately from the subject and the copy."""
    from random import Random
    rng = Random(39)
    night = theme == 'night'
    water = theme == 'water'
    snow = theme == 'snow'
    sky, horizon, far, near, field, bottom = {
        'day': ('54bdff', 'fffbe0', '9ed9ca','75c39e','c1e762','589b44'),
        'night': ('342368', 'c1b7f9', '857eb7','5e659d','526897','203456'),
        'snow': ('76c9fc', 'e7fafe', 'a5cfe3','8fbada','efffff','9acbea'),
        'water': ('44bdf8', 'ebfffa','83d0c6','66bca4','58dfe5','1389bd'),
        'sunset': ('ffab8b','fff5ab','e1b58c','99b980','dfdc68','839741')
    }[theme]
    bg = Image.new('RGB', (340,180))
    d = ImageDraw.Draw(bg)

    def blend(a,b,f):
        return tuple(round(x*(1-f)+y*f) for x,y in zip(bytes.fromhex(a),bytes.fromhex(b)))

    def rect(x,y,w,h,c):
        d.rectangle((x,y,x+w-1,y+h-1),fill=c)

    def cube(x,y,w,h,t,colors):
        # Front, side, top. Far scenery has a cooler palette than the subject.
        rect(x,y,w,h,colors[0])
        d.polygon([(x+w,y),(x+w+t,y-t//2),(x+w+t,y+h-t//2-1),(x+w,y+h-1)],colors[1])
        d.polygon([(x,y),(x+t,y-t//2),(x+w+t,y-t//2),(x+w,y)],colors[2])
        for i in range(w*h//19):
            a,b=rng.randrange(w),rng.randrange(h)
            rect(x+a,y+b,min(3,w-a),min(3,h-b),
                 blend(colors[0][1:],rng.choice(colors[1:])[1:],.28))

    for y in range(105):
        d.line((0,y,339,y),blend(sky,horizon,(y/105)**.86))
    if night:
        for i in range(63):
            x,y = rng.randrange(340),rng.randrange(91)
            rect(x,y,1+i%2,1+i%2,'#ffefb8')
            if i%7 == 1:
                rect(x-2,y,6,2,'#fffbe4')
                rect(x,y-2,2,6,'#fffbe4')
    else:
        for x,y,k in [(282,25,3),(-14,48,3),(198,18,1),(98,36,1),(247,53,2),(28,10,1)]:
            col = blend(sky,'ffffff',.82)
            rect(x, y, 23*k, 3*k, col)
            rect(x+4*k, y-k*2, 11*k, 3*k, col)
            rect(x+7*k, y-k*4, 6*k, 4*k, col)
            rect(x, y+3*k, 22*k, k, blend(sky,'ffffff',.65))

    for i, (color, base, step) in enumerate([(far,75,10),(near,89,7)]):
        y=base
        for x in range(0,340,step):
            y=max(base-14,min(base+8,y+rng.choice([-6,-3,0,3,6])))
            yy=y+int((1-abs(x-170)/170)*10)
            rect(x,yy,step,110-yy,'#'+color)
            if i==0 and y<base-9:
                rect(x,yy,step,4,blend(color,'ffffff',.65))
    for y in range(102,180):
        d.line((0,y,339,y),blend(field,bottom,((y-102)/78)**1.2))
    for i in range(500):
        x,y = rng.randrange(340),rng.randrange(103,180)
        t=(y-102)/78
        rect(x,y,rng.randint(2,12),rng.randint(1,2+int(3*t)),
             blend(field,bottom,min(1,max(0,t+rng.uniform(-.23,.23)))))

    bark = ('#945f43','#704034','#cc9961') if not night else ('#454573','#2a325a','#655383')
    leaves = {
        'day': ('#77b842','#459652','#aee456'),
        'snow': ('#79b8c7','#5296af','#f6faff'),
        'night': ('#355689','#283b69','#597bb1'),
        'water': ('#57b758','#328964','#a3dd52'),
        'sunset': ('#df8343','#b3513f','#ffbe4f')
    }[theme]
    for x,y,w in [(36,106,11),(276,105,13),(-8,112,21),(321,111,24)]:
        cube(x,y-w*2,w//2,w*2,w//3,bark)
        cube(x-w,y-w*3,w*2+w//3,w*2-2,w,leaves)
        cube(x-w//2,y-w*4+4,w+w//3,w,w//2,leaves)
    for s in [-1,1]:
        top = ('#74b73b','#479149','#c4eb62') if not night else ('#385071','#223a5b','#507695')
        if snow: top=leaves
        for i in range(3):
            x,y = (s+1)*170 + s*(42*i-73) - 23, 121+i*12
            cube(x,y,47,29,16,bark)
            cube(x,y-5,47,8,16,top)
        for i in range(8):
            x,y = 170+s*rng.randint(116,169), rng.randint(137,181)
            cube(x,y,20,22,11,top)
        if not night:
            for x,y,c in [(44,137,'#fff8dd'),(26,148,'#ff523c'),(63,157,'#ffcd29')]:
                x=170+s*(170-x)
                rect(x,y,2,14,'#438937')
                rect(x-3,y+6,4,3,'#64b535')
                rect(x-4,y-2,10,5,c)
                rect(x-1,y-5,4,11,c)
                rect(x-1,y-1,4,4,'#ffa623')
    if water:
        for i in range(65):
            x,y=rng.randint(56,282),rng.randint(104,180)
            rect(x,y,rng.randint(4,13),1,'#a5f4ef')
    return bg.resize((1360,720), Image.Resampling.NEAREST).filter(ImageFilter.GaussianBlur(3.1))


def theme_for(word):
    if word in ('star','moon','x-ray','robot','yellow','rainbow'):
        return 'night'
    if word in ('water','fish','jellyfish','octopus','otter','turtle','duck','quack','frog'):
        return 'water'
    if word in ('igloo','penguin','wolf','yak'):
        return 'snow'
    if word in ('train','lion','kangaroo','volcano','house','fox','violin','guitar','horse','jet','zebra','zoo'):
        return 'sunset'
    return 'day'


@lru_cache(maxsize=80)
def font(path, size):
    return ImageFont.truetype(path, size)


def labels(letter, word, accent=False):
    page = Image.new('RGBA', (1360,720))
    d = ImageDraw.Draw(page)
    navy = '#15294a'
    yellow = '#ffdf44'

    def title(text, x, y, size, maxw, border, light=False):
        face = font(LATIN, size)
        if face.getlength(text)>maxw:
            face=font(LATIN, int(size*maxw/face.getlength(text)))
        left, top, right, bot = face.getbbox(text)
        xy=(round(x-(left+right)/2), round(y-(top+bot)/2))
        # The target grapheme is yellow, even for the final x in "box".
        index=text.lower().index(letter.lower())
        for dy,c,stroke in [(border,navy,border),(0,yellow if light else '#fffdf0',border)]:
            d.text((xy[0],xy[1]+dy),text,font=face,fill=c,stroke_fill=navy,stroke_width=stroke)
        dx=face.getlength(text[:index+1])-face.getlength(text[index])
        d.text((xy[0]+dx, xy[1]), text[index], font=face, fill=yellow)

    title(letter+letter.lower(),311,106,148 if accent else 138,164 if accent else 151,10,accent)
    if accent:
        for x,y in [(232,40),(390,155)]:
            d.rectangle((x-12,y-4,x+12,y+4),fill='#fffbd9')
            d.rectangle((x-4,y-12,x+4,y+12),fill='#fffbd9')
    zh=WORDS[word]
    han=font(CJK,74)
    zw=han.getlength(zh)
    size=166
    width=min(856-zw-44, font(LATIN,size).getlength(word))
    title(word,680-(zw+44)/2,596,size,width,12)
    cx=680+(width+44)/2
    l,t,r,b=han.getbbox(zh)
    xy=(round(cx-(r+l)/2),round(603-(t+b)/2))
    for dy,sw in [(6,9),(0,9),(0,1)]:
        d.text((xy[0],xy[1]+dy),zh,font=han,stroke_width=sw,stroke_fill=navy if sw>1 else '#ffffed',fill='#ffffed')
    return page


def cards(letter,word):
    background = landscape(theme_for(word))
    raw = sprites(word)
    text = labels(letter,word)
    accent = labels(letter,word,True)
    # Move a wide model only as far as needed for the letter in the top left.
    # All poses keep the same origin. The narrowest crop must contain both layers.
    bounds = ImageChops.lighter(text.getchannel('A'),accent.getchannel('A'))
    for width in (770,712,650,590):
        poses = [im.resize((width,round(width*467/770)),Image.Resampling.LANCZOS) for im in raw]
        y = 493-poses[0].height
        x = 680-width//2
        for pose in poses:
            top = pose.crop((0,0,width,max(1,190-y))).getbbox()
            if top:
                x = max(x, 419-top[0])
        if x+width//2 <= 745:
            break
    x0,_,x1,_ = poses[0].getbbox()
    radius = int((x1-x0)*.42)
    cx = x+(x0+x1)//2
    shadow = Image.new('L', background.size)
    ImageDraw.Draw(shadow).ellipse((cx-radius,452,cx+radius,509),fill=114)
    shade = Image.composite(Image.new('RGB',background.size,'#17383a'),background,
                            shadow.filter(ImageFilter.GaussianBlur(13)))
    for i,pose in enumerate([*poses,poses[0]]):
        mask = Image.new('L', background.size)
        mask.paste(pose.getchannel('A'),(x,y))
        overlap = ImageChops.multiply(mask,bounds)
        assert overlap.getextrema()[1]<16, (word,i,'letter overlap')
        left,top,right,bottom = ImageChops.lighter(bounds,mask).getbbox()
        assert left>=206 and right<=1154 and top>=10 and bottom<=711, (word,i,(left,top,right,bottom))
        card = shade.copy()
        card.paste(pose,(x,y),pose)
        layer = accent if i==4 else text
        card.paste(layer,(0,0),layer)
        yield card


def crop(card, device):
    w,h = SIZES[device]
    width = round(720*w/h)
    left = (card.width-width)//2
    return card.crop((left,0,left+width,720)).resize((w,h),Image.Resampling.LANCZOS)
