# v8.9 : icones hp, spk, gear, swap ajoutees. v8.1 : polices + icones + interrupteurs du menu "A centre" -> menu2.h
from PIL import Image, ImageDraw, ImageFont
import math
IF='/usr/share/fonts/opentype/inter/'; DJ='/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf'
K=8
EXTRA='éèçà‹›↑↓←→○·♪É×…ôê'
chars=[chr(c) for c in range(32,127)]+list(EXTRA)
out=["/* genere par gen-menu2.py (v8.1) */","typedef struct { const unsigned char *w, *adv; const unsigned short *off; const unsigned char *data; int th; } MFont;"]
def font(name,file,size,th):
    f=ImageFont.truetype(IF+file,size*K); fb=ImageFont.truetype(DJ,int(size*0.95)*K)
    W,ADV,OFF,DATA=[],[],[],[]
    for ch in chars:
        ff=fb if ch in '♪' else f
        adv=ff.getlength(ch)/K; w=int(adv)+3
        im=Image.new('L',(w*K,th*K),0); ImageDraw.Draw(im).text((K,th*K//2),ch,font=ff,fill=255,anchor='lm')
        m=im.resize((w,th),Image.LANCZOS); px=list(m.tobytes())
        OFF.append(len(DATA)); W.append(w); ADV.append(int(round(adv)))
        for i in range(0,len(px),2):
            a=px[i]>>4; b=(px[i+1]>>4) if i+1<len(px) else 0; DATA.append(a|(b<<4))
    out.append(f"static const unsigned char {name}_W[]={{{','.join(map(str,W))}}};")
    out.append(f"static const unsigned char {name}_ADV[]={{{','.join(map(str,ADV))}}};")
    out.append(f"static const unsigned short {name}_OFF[]={{{','.join(map(str,OFF))}}};")
    out.append(f"static const unsigned char {name}_D[]={{{','.join(map(str,DATA))}}};")
    out.append(f"static const MFont {name}={{{name}_W,{name}_ADV,{name}_OFF,{name}_D,{th}}};")
font('FBODY','Inter-Regular.otf',11,16)
font('FMED','Inter-Medium.otf',11,16)
font('FTITLE','Inter-SemiBold.otf',14,20)
font('FSMALL','Inter-Regular.otf',9,14)
# icones : masques 4 bits, IS x IS
def bt_rune(d,cx,cy,s,w):
    pts=[(cx-s*0.45,cy-s*0.35),(cx+s*0.45,cy+s*0.35),(cx,cy+s*0.8),(cx,cy-s*0.8),(cx+s*0.45,cy-s*0.35),(cx-s*0.45,cy+s*0.35)]
    d.line(pts,fill=255,width=int(w),joint='curve')
def pack(im,IS):
    m=im.resize((IS,IS),Image.BOX); px=list(m.tobytes()); D=[]
    for i in range(0,len(px),2): D.append((px[i]>>4)|((px[i+1]>>4)<<4))
    return D
def icon(kind,IS,s):
    k=K; im=Image.new('L',(IS*k,IS*k),0); d=ImageDraw.Draw(im); cx=cy=IS*k/2; S=lambda v:v*k
    if kind=='bt':   # v8.10d : choix RetroMasta = B (rune lisse epaisse)
        c=IS*k/2
        pts=[(c-3.2*k,c-3*k),(c+3.2*k,c+3*k),(c,c+6.2*k),(c,c-6.2*k),(c+3.2*k,c-3*k),(c-3.2*k,c+3*k)]
        d.line(pts,fill=255,width=int(1.9*k),joint='curve'); return pack(im,IS)
    if kind=='hp':   # v8.10d : A (casque net)
        w=int(1.6*k); d.arc([2.5*k,2.5*k,13.5*k,14*k],180,360,fill=255,width=w)
        d.rounded_rectangle([2*k,8*k,5.5*k,13.5*k],radius=1.3*k,fill=255); d.rounded_rectangle([10.5*k,8*k,14*k,13.5*k],radius=1.3*k,fill=255)
        return pack(im,IS)
    if kind=='spk':  # v8.10d : B (haut-parleur 2 ondes)
        d.polygon([(2*k,6*k),(5*k,6*k),(9*k,2.5*k),(9*k,13.5*k),(5*k,10*k),(2*k,10*k)],fill=255)
        d.arc([5*k,4.5*k,12*k,11.5*k],-50,50,fill=255,width=int(1.4*k)); d.arc([4*k,1.5*k,15*k,14.5*k],-50,50,fill=255,width=int(1.4*k))
        return pack(im,IS)
    if kind=='gear': # v8.10d : B (curseurs)
        for y,xk in ((4,10),(8,5),(12,9)):
            d.rectangle([2*k,(y-0.6)*k,14*k,(y+0.6)*k],fill=255); d.ellipse([(xk-1.8)*k,(y-1.8)*k,(xk+1.8)*k,(y+1.8)*k],fill=255)
        return pack(im,IS)
    if kind=='pair':  # v8.10c : croix de 2 px calee sur la grille (nette)
        c=IS//2; d.rectangle([(c-1)*k,(c-5)*k,(c+1)*k-1,(c+5)*k-1],fill=255); d.rectangle([(c-5)*k,(c-1)*k,(c+5)*k-1,(c+1)*k-1],fill=255)
        return pack(im,IS)
    elif kind=='pair':
        d.line([cx-S(5*s),cy,cx+S(5*s),cy],fill=255,width=int(S(1.5*s))); d.line([cx,cy-S(5*s),cx,cy+S(5*s)],fill=255,width=int(S(1.5*s)))
    elif kind=='app':
        r=S(5.5*s); d.ellipse([cx-r,cy-r,cx+r,cy+r],outline=255,width=int(S(1.3*s))); d.pieslice([cx-r,cy-r,cx+r,cy+r],90,270,fill=255)
    elif kind=='wifi':
        for r in (S(7*s),S(4.3*s)): d.arc([cx-r,cy-r+S(3*s),cx+r,cy+r+S(3*s)],225,315,fill=255,width=int(S(1.4*s)))
        r=S(1.3*s); d.ellipse([cx-r,cy+S(3*s)-r,cx+r,cy+S(3*s)+r],fill=255)
    elif kind=='note':
        d.text((cx,cy+S(0.5)),"♪",font=ImageFont.truetype(DJ,int(S(12*s))),fill=255,anchor='mm')
    elif kind=='game':
        d.rounded_rectangle([cx-S(6.5*s),cy-S(3.5*s),cx+S(6.5*s),cy+S(4*s)],radius=S(3.5*s),outline=255,width=int(S(1.3*s)))
        r=S(1.1*s); d.ellipse([cx+S(3*s)-r,cy-r,cx+S(3*s)+r,cy+r],fill=255)
        d.line([cx-S(5*s),cy+S(0.3),cx-S(1.5*s),cy+S(0.3)],fill=255,width=int(S(1.1*s)))
    elif kind=='hp':
        w=int(S(1.5*s)); d.arc([cx-S(5.6*s),cy-S(6*s),cx+S(5.6*s),cy+S(5.2*s)],195,345,fill=255,width=w)
        d.rounded_rectangle([cx-S(6.4*s),cy-S(0.5*s),cx-S(3.4*s),cy+S(5.2*s)],radius=S(1.2*s),fill=255)
        d.rounded_rectangle([cx+S(3.4*s),cy-S(0.5*s),cx+S(6.4*s),cy+S(5.2*s)],radius=S(1.2*s),fill=255)
    elif kind=='spk':
        d.polygon([(cx-S(6*s),cy-S(2.2*s)),(cx-S(3*s),cy-S(2.2*s)),(cx+S(1*s),cy-S(5.6*s)),(cx+S(1*s),cy+S(5.6*s)),(cx-S(3*s),cy+S(2.2*s)),(cx-S(6*s),cy+S(2.2*s))],fill=255)
        d.arc([cx-S(1.5*s),cy-S(4.2*s),cx+S(5.5*s),cy+S(4.2*s)],-55,55,fill=255,width=int(S(1.4*s)))
    elif kind=='gear':
        pts=[]
        for i in range(16):
            a=i*math.pi/8; r=S((6.6 if i%2==0 else 5.0)*s); pts.append((cx+r*math.cos(a),cy+r*math.sin(a)))
        d.polygon(pts,fill=255); r=S(2.2*s); d.ellipse([cx-r,cy-r,cx+r,cy+r],fill=0)
    elif kind=='swap':
        w=int(S(1.4*s))
        d.line([cx-S(4.5*s),cy-S(2.3*s),cx+S(3.5*s),cy-S(2.3*s)],fill=255,width=w); d.polygon([(cx+S(3*s),cy-S(5*s)),(cx+S(6.2*s),cy-S(2.3*s)),(cx+S(3*s),cy+S(0.4*s))],fill=255)
        d.line([cx+S(4.5*s),cy+S(2.8*s),cx-S(3.5*s),cy+S(2.8*s)],fill=255,width=w); d.polygon([(cx-S(3*s),cy+S(0.1*s)),(cx-S(6.2*s),cy+S(2.8*s)),(cx-S(3*s),cy+S(5.5*s))],fill=255)
    elif kind=='lang':
        w=int(S(1.3*s)); r=S(6*s); d.ellipse([cx-r,cy-r,cx+r,cy+r],outline=255,width=w)
        d.ellipse([cx-S(2.6*s),cy-r,cx+S(2.6*s),cy+r],outline=255,width=w); d.line([cx-r,cy,cx+r,cy],fill=255,width=w)
    m=im.resize((IS,IS),Image.LANCZOS); px=list(m.tobytes()); D=[]
    for i in range(0,len(px),2): D.append((px[i]>>4)|((px[i+1]>>4)<<4))
    return D
IS=16
out.append(f"#define ICO2_S {IS}")
for kind in ('bt','pair','app','wifi','note','game','hp','spk','gear','swap','lang'):
    out.append(f"static const unsigned char ICO2_{kind.upper()}[]={{{','.join(map(str,icon(kind,IS,0.9)))}}};")
out.append(f"static const unsigned char ICO2_HEAD[]={{{','.join(map(str,icon('bt',IS,1.2)))}}};")
# interrupteurs 24x12 : couleur ARGB (0xAABBGGRR)
def toggle(on):
    w,h=24,12; im=Image.new('RGBA',(w*K,h*K),(0,0,0,0)); d=ImageDraw.Draw(im)
    if on:
        d.rounded_rectangle([0,0,w*K-1,h*K-1],radius=h*K/2,fill=(64,156,255,255))
        cx=(w-h/2)*K; r=4.2*K; d.ellipse([cx-r,h*K/2-r,cx+r,h*K/2+r],fill=(255,255,255,255))
    else:
        d.rounded_rectangle([0,0,w*K-1,h*K-1],radius=h*K/2,outline=(110,112,122,255),width=int(1.3*K))
        cx=(h/2)*K; r=3.6*K; d.ellipse([cx-r,h*K/2-r,cx+r,h*K/2+r],fill=(140,142,152,255))
    m=im.resize((w,h),Image.LANCZOS); P=[]
    for (r,g,b,a) in m.getdata(): P.append((a<<24)|(b<<16)|(g<<8)|r)
    return P
out.append("#define TOG_W 24\n#define TOG_H 12")
out.append("static const unsigned int TOG_ON[]={"+",".join("0x%08X"%v for v in toggle(True))+"};")
out.append("static const unsigned int TOG_OFF[]={"+",".join("0x%08X"%v for v in toggle(False))+"};")
open('menu2.h','w').write("\n".join(out)+"\n")
print("ok")
