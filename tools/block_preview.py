"""Create local review copies from the exact JPEGs and cue times in the SD archives."""
import argparse
import base64
import io
import json
import subprocess
import wave
from concurrent.futures import ThreadPoolExecutor
from contextlib import ExitStack
from pathlib import Path
from zipfile import ZipFile
from PIL import Image

from block_cards import WORDS
from block_pack import LEAD, PACK, ROOT, SIZES, SONGS, archive


def timings(z, letter):
    rows = z.read(f'{PACK}{letter}/cues.txt').decode().splitlines()
    for row in rows:
        ms,word,_,pose = map(int,row.split())
        yield max(ms-LEAD,0),word,pose


def frame(z,letter,word,pose):
    return z.read(f'{PACK}{letter}/B/w{word}e{pose:02}.jpg')


def movie(z,letter,source,output):
    wav = source/letter/'10-full.wav'
    if wav.read_bytes()!=z.read(f'{PACK}{letter}/10-full.wav'):
        raise ValueError(f'{letter} audio mismatch')
    with wave.open(str(wav)) as track:
        duration = track.getnframes()/track.getframerate()
    # Add two seconds of still image to the exported clip. Hardware uses hold_last.
    rate=20
    cues = list(timings(z,letter))
    cmd=['ffmpeg','-loglevel','error','-y','-f','image2pipe','-framerate',str(rate),
         '-vcodec','mjpeg','-i','pipe:0','-i',str(wav),'-vf',
         'scale=in_range=full:out_range=tv:in_color_matrix=bt601:out_color_matrix=bt709,format=yuv420p',
         '-color_primaries','bt709','-colorspace','bt709','-color_trc','bt709','-c:v','libx264',
         '-threads','3','-crf','17','-preset','veryfast','-c:a','aac','-b:a','96k',
         '-af','apad=pad_dur=2','-movflags','+faststart',str(output)]
    with subprocess.Popen(cmd,stdin=subprocess.PIPE) as proc:
        for i,(start,word,pose) in enumerate(cues):
            end = cues[i+1][0] if i+1<len(cues) else duration*1000+2000
            data = frame(z,letter,word,pose)
            for _ in range(round(start*rate/1000),round(end*rate/1000)):
                proc.stdin.write(data)
        proc.stdin.close()
        if proc.wait():
            raise RuntimeError(f'Failed to encode {letter}')


def movies(source):
    with ZipFile(archive('tab5')) as z, ZipFile(ROOT/'block-abc-mp4.zip','w') as out:
        for letter,words in SONGS.items():
            # Reuse the local video path, then restore A from the finished archive.
            target = ROOT/'block-abc-sample.mp4'
            movie(z,letter,source,target)
            out.write(target,f"{letter}-{'-'.join(words)}.mp4")
            print(letter,target.stat().st_size,flush=True)
    with ZipFile(ROOT/'block-abc-mp4.zip') as out:
        target.write_bytes(out.read(out.namelist()[0]))


def sheets():
    contact = Image.new('RGB',(240*6,135*13))
    with ZipFile(archive('adv')) as z:
        for i,letter in enumerate(SONGS):
            for j in range(3):
                im = Image.open(io.BytesIO(frame(z,letter,j+1,0)))
                contact.paste(im,((i%2*3+j)*240,i//2*135))
    contact.save(ROOT/'block-abc-all.jpg',quality=97,subsampling=0)
    with ZipFile(archive('tab5')) as z:
        page = Image.new('RGB',(1280,720))
        for i,(l,w,p) in enumerate([('C',1,1),('A',3,1),('F',2,2),('S',2,1)]):
            with Image.open(io.BytesIO(frame(z,l,w,p))) as im:
                page.paste(im.resize((640,360),Image.Resampling.LANCZOS),(i%2*640,i//2*360))
        page.save(ROOT/'block-abc-preview.jpg',quality=95,subsampling=0)



def data_url(kind,data):
    return 'data:'+kind+';base64,'+base64.b64encode(data).decode('ascii')


def gallery():
    """An offline player. Each song's frames are parsed only when selected."""
    with ExitStack() as stack:
        packs={device:stack.enter_context(ZipFile(archive(device))) for device in SIZES}
        output=stack.enter_context((ROOT/'block-abc-player.html').open('w'))
        template=Path(__file__).with_suffix('.html').read_text()
        start,end=template.split('<!--SONGS-->')
        output.write(start)

        def song(letter):
            hd=packs['tab5']
            wav=hd.read(f'{PACK}{letter}/10-full.wav')
            audio=subprocess.check_output(['ffmpeg','-v','error','-i','pipe:0','-b:a','96k',
                                           '-f','mp3','pipe:1'],input=wav)
            cues=list(timings(hd,letter))
            names=[w+' · '+WORDS[w] for w in SONGS[letter]]
            data={'words':names,'cues':cues,'audio':data_url('audio/mpeg',audio)}
            for device,z in packs.items():
                images={}
                for _,i,p in cues:
                    key=f'{i}-{p}'
                    if key in images:
                        continue
                    jpg=frame(z,letter,i,p)
                    if device=='tab5':
                        compact=io.BytesIO()
                        with Image.open(io.BytesIO(jpg)) as im:
                            im.save(compact,'WEBP',quality=88,method=2)
                        images[key]=data_url('image/webp',compact.getvalue())
                    else:
                        images[key]=data_url('image/jpeg',jpg)
                data[device]=images
            return f'<script id="song-{letter}" type="application/json">'+json.dumps(data)+'</script>'

        with ThreadPoolExecutor(3) as pool:
            for block in pool.map(song,SONGS):
                output.write(block)
        output.write(end)


if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--movies',type=Path,metavar='US_KID')
    ap.add_argument('--gallery',action='store_true')
    args=ap.parse_args()
    if args.gallery:
        gallery()
    sheets()
    if args.movies:
        movies(args.movies)
