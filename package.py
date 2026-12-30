import json, sys, subprocess, zipfile
from pathlib import Path
if len(sys.argv)>1:
    from PIL import Image,ImageDraw,ImageFont
    font=ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf',20)
    img=Image.new('L',(13,24*95))
    draw=ImageDraw.Draw(img)
    for i in range(95):
        draw.text((0,24*i),chr(32+i),255,font=font)
    Path('build/font.h').write_text('static const unsigned char font[]={'+','.join(map(str,img.tobytes()))+'};')
    sys.exit()
def rev(path):
    return subprocess.check_output(['git','-C',path,'rev-parse','HEAD'],text=True).strip()
url='https://github.com/TempestWay/chimera-core-wipeout-recomp'
version='0.2.0-dev-'+rev('.')[:8]
config=dict(coreName='wipeout-recomp',kind='game',systemId='WOOC',
    systemNames={'WOOC':'WipEout Omega Collection (runtime test)'},author='TempestWay',
    url=url,version=version,runsOn=['windows-x86_64','linux-x86_64'],romFile='rom',
    deterministic=False,memoryLayoutMiB=[128,4,32,4,6144],
    video=dict(drawEveryFrame=True,width=960,height=540,vsyncNumerator=60,
               vsyncDenominator=1,getBgra='GetVideoBgra'),
    audio=dict(samplesPerFrame=800,channels=2,rate=48000,get='GetAudio'),
    input=dict(name='Diagnostics',buttons=['P1 A'],axes=[],mnemonics={'A':'A'}),
    settings=[],firmware=[])
files={'waterbox.config':config,
       'build.json':dict(version=version,source=dict(commit=rev('.'),origin=url,dirty=False),
                         guestKit=dict(name='miniBox',commit=rev('kit')),
                         upstream=dict(name='miniz',pin=rev('miniz'))),
       'file_slots.json':dict(slots=[dict(id='game',title='game.title',min=1,max=1,
                                          formats=['zip'],help='game.help')]),
       'languages/en.json':dict(texts={'game.title':'Game ZIP','game.help':'EU 01.07. Diagnostic runtime test. Press A for details.'})}
with zipfile.ZipFile('build/wipeout-recomp.chimeraCore','w',zipfile.ZIP_DEFLATED) as z:
    z.write('build/core.wbx','core.wbx')
    for name,obj in files.items(): z.writestr(name,json.dumps(obj,indent=2))
    z.writestr('LICENSES.md','\n\n'.join(Path(p).read_text() for p in
        ['LICENSE','upstream/gpu/VENDOR.txt','kit/LICENSE','kit/NOTICE','miniz/LICENSE','/usr/share/doc/fonts-dejavu-core/copyright']))



