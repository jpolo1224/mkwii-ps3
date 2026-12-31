import sys
from PIL import Image,ImageDraw,ImageOps
d=sys.argv[1]; s=Image.new('RGB',(1920,1290))
for n in range(9):
    im=ImageOps.exif_transpose(Image.open(f'{d}/{n}.img')).convert('RGB'); im.thumbnail((640,430)); s.paste(im,(n%3*640,n//3*430)); ImageDraw.Draw(s).text((n%3*640+5,n//3*430+5),str(n),fill=(255,0,0))
s.save(f'{d}/sheet.jpg')
