#!/usr/bin/env python3
"""AC-02: WCAG contrast of the UI token pairs actually used in ui.c.
Run: python3 tools/contrast_check.py  (exit 1 if a text pair < 4.5)"""
def lum(rgb):
 def f(v):
  v/=255.0
  return v/12.92 if v<=0.03928 else ((v+0.055)/1.055)**2.4
 r,g,b=(rgb>>16)&255,(rgb>>8)&255,rgb&255
 return 0.2126*f(r)+0.7152*f(g)+0.0722*f(b)
def ratio(a,b):
 la,lb=lum(a),lum(b);hi,lo=max(la,lb),min(la,lb);return (hi+0.05)/(lo+0.05)
INK=0xE8F2E9;MUTED=0xB3C2B5;BASES={0x06140A:"padrao",0x050607:"oled",0x101A1E:"classico",0x0A1114:"grafite"}
ACCENTS=[0x7772DB,0x37B9A4,0xE07C97,0x82AFB2,0xB1B7C6,0xBAD0D3]
def main():
 bad=0
 for base,name in BASES.items():
  for fg,label in [(INK,"ink"),(MUTED,"muted")]:
   r=ratio(fg,base);print(f"{label} sobre {name}: {r:.2f}")
   if r<4.5:bad+=1
 for a in ACCENTS:
  print(f"accent {a:06x} sobre base: {ratio(a,0x06140A):.2f} (grafico, min 3.0)")
  if ratio(a,0x06140A)<3.0:bad+=1
 return 1 if bad else 0
if __name__=="__main__":raise SystemExit(main())
