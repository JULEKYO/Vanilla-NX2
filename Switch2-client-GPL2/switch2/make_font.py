#!/usr/bin/env python3
"""Build a small monochrome bitmap atlas from the bundled SIL OFL Jost (ASCII)."""
from PIL import Image, ImageFont, ImageDraw
from pathlib import Path
here=Path(__file__).resolve().parent
head=['/* Generated with make_font.py, using Jost under SIL OFL 1.1. */',
      '#ifndef UI_FONT_DATA_H','#define UI_FONT_DATA_H',
      '#include <stdint.h>',
      'typedef struct { uint32_t off; uint16_t w,h; int16_t x,y,adv; } UiGlyph;']
for name,source in [('reg','Jost_400Regular.ttf'),('bold','Jost_700Bold.ttf')]:
   f=ImageFont.truetype(str(here/'fonts'/source),48)
   pix=[]; boxes=[]
   for cp in range(32,127):
       c=chr(cp); l,t,r,b=f.getbbox(c,anchor='ls'); w=r-l;h=b-t
       off=len(pix);adv=round(f.getlength(c)*64)
       if w*h:
          img=Image.new('L',(w,h));ImageDraw.Draw(img).text((-l,-t),c,font=f,anchor='ls',fill=255);pix.extend(img.getdata())
       boxes.append((off,w,h,l,t,adv))
   head.append(f'static const UiGlyph glyph_{name}[]={{')
   head+=['{'+','.join(map(str,g))+'},' for g in boxes];head.append('};')
   head.append(f'static const uint8_t pixels_{name}[]={{')
   for i in range(0,len(pix),32): head.append(','.join(map(str,pix[i:i+32]))+',')
   head.append('};')
head.append('#endif')
(here/'ui_font_data.h').write_text('\n'.join(head)+'\n')
