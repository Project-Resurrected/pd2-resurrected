from pathlib import Path
from PIL import Image,ImageDraw
for dr in Path('maps').iterdir():
 files=sorted(dr.glob('*.png'))
 out=Image.new('RGB',(360*len(files),385),'#282828')
 for i,f in enumerate(files):
  im=Image.open(f);im.thumbnail((360,360));out.paste(im,(i*360,25));ImageDraw.Draw(out).text((i*360,4),f.name)
 out.save(dr.name+'-maps.png')
