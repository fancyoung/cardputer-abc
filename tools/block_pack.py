"""Build the four SD archives directly, without copying or modifying the source pack."""
import argparse
import io
import wave
from array import array
from concurrent.futures import ThreadPoolExecutor
from contextlib import ExitStack
from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED

from block_cards import ROOT, SONGS, SIZES, cards, compile_renderer, crop

META = """Block ABC
name-zh=方块儿歌
style=B
intro_ms=0
finale=hold_last
"""
PACK = 'packs/block-abc/'
LEAD = 150  # Both ADV and Faces read cues this many milliseconds early.
# Return to the neutral pose between discrete beats. Cumulative actions such as
# bites and peeling instead progress directly from one stage to the next.
REBOUND = set(('ant ambulance ball cat car dog duck elephant engine fish frog fox goat '
               'guitar horse house igloo insect jet key kangaroo lion moon monkey nose nest '
               'otter ostrich pig queen quiet quack rabbit robot rainbow sun star tiger '
               'train van violin volcano water wolf yellow').split())


def intro_pulses(wav, end):
    """Select up to four clearly separated attacks in the spoken intro."""
    with wave.open(str(wav)) as stream:
        assert (stream.getframerate(),stream.getsampwidth(),stream.getnchannels()) == (24000,2,1)
        samples = array('h',stream.readframes(end*24))
    # 50 ms windows. Only animate the letters during the intro.
    env = [sum(abs(v) for v in samples[i:i+1200]) for i in range(0,len(samples),1200)]
    peaks = [(env[i]-min(env[i-5:i]),i) for i in range(6,len(env)-12)
             if env[i] > .24*max(env) and env[i]==max(env[i-3:i+4])]
    selected = []
    for _,i in sorted(peaks,reverse=True):
        if all(abs(i-j)>=17 for j in selected):
            selected.append(i)
            if len(selected)==4:
                break
    return [i*50 for i in sorted(selected)]


def timeline(folder):
    letter = folder.name
    rows = [list(map(int,line.split())) for line in (folder/'cues.txt').read_text().splitlines() if line.strip()]
    words = SONGS[letter]
    first = next(r[0] for r in rows if 1<=r[1]<=3)
    result = [(0,1,0)]
    if not any(r[1]==0 and r[0]<first for r in rows):
        for ms in intro_pulses(folder/'10-full.wav', first):
            result.extend([(ms,1,4),(ms+330,1,0)])
    current, last_letter = 1, False
    stomps = iter((1,0,2,0))
    for i,row in enumerate(rows):
        ms, index, effect = row[:3]
        if index==9:
            result.append((ms,3,0))
            break
        if index==0:
            # "A is for ..." keeps the picture and briefly emphasizes Aa.
            if not last_letter and ms - result[-1][0] >= 190:
                result.append((ms,current,4))
            last_letter=True
            continue
        current, last_letter = index, False
        if not effect:
            result.append((ms,index,0))
            continue
        word = words[index-1]
        at = ms+LEAD
        if word=='dinosaur':
            # The original D audio has two stomps followed by a long roar.
            result.append((at,index,next(stomps)))
            if rows[i+1][1]==9:
                result.append((at+280,index,3))
            continue
        result.append((at,index,row[3]))
        nxt = rows[i+1]
        if word in REBOUND:
            gap = nxt[0] + (LEAD if nxt[2] else 0) - at
            # Keep a visible landing even when all three hops take < 1 second.
            if word in ('rabbit','frog','kangaroo','ball') and 180 <= gap < 295:
                result.append((at+gap//2,index,0))
            elif gap>=295:
                result.append((at+min(420, int(gap*.58)),index,0))
    if len(result)>48 or any(a[0]>=b[0] for a,b in zip(result,result[1:])):
        raise ValueError((letter,result))
    return ''.join(f'{ms} {i} 1 {pose}\n' for ms,i,pose in result)


def render(entry):
    letter,index,word = entry
    frames = {key:{} for key in SIZES}
    for pose,card in enumerate(cards(letter,word)):
        for device in frames:
            image = crop(card,device)
            target = io.BytesIO()
            image.save(target,format='JPEG',quality=91 if device=='tab5' else 94,
                       subsampling=0,progressive=False,optimize=True)
            frames[device][f'w{index}e{pose:02}.jpg'] = target.getvalue()
            if not pose:
                frames[device][f'w{index}m00.jpg'] = target.getvalue()
    return letter,frames


def archive(device):
    return ROOT/f'block-abc-{device}.zip'


def build(source):
    compile_renderer()
    cues = {letter:timeline(source/letter) for letter in SONGS}
    tasks = [(letter,i,w) for letter,words in SONGS.items() for i,w in enumerate(words,1)]
    with ExitStack() as stack, ThreadPoolExecutor(3) as pool:
        archives = {device:stack.enter_context(ZipFile(archive(device),'w')) for device in SIZES}
        for z in archives.values():
            z.writestr(PACK+'pack.txt',META)
            z.write(source/'ding.wav',PACK+'ding.wav')
            for letter in SONGS:
                z.writestr(PACK+letter+'/cues.txt',cues[letter])
                z.write(source/letter/'10-full.wav',PACK+letter+'/10-full.wav',compress_type=ZIP_DEFLATED)
        for letter,frames in pool.map(render,tasks):
            for device,z in archives.items():
                # Faces remembers the most recent style in NVS without a fallback.
                for style in ('AB' if device=='faces' else 'B'):
                    for name,data in frames[device].items():
                        z.writestr(f'{PACK}{letter}/{style}/{name}',data)
            if 'w3m00.jpg' in frames['adv']:
                print(letter,len(cues[letter].splitlines()),'cues',flush=True)


if __name__=='__main__':
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('source',type=Path,help='us-kid folder with original 10-full.wav and cues.txt')
    build(ap.parse_args().source)
