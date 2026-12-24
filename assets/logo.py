import numpy as np, math, random
from PIL import Image, ImageDraw, ImageFont, ImageFilter
random.seed(7); np.random.seed(7)
Wd, Ht = 1700, 820
out = Image.new("RGBA", (Wd, Ht), (0, 0, 0, 0))

def grad(t):
    # 0 = hot core (white-yellow) .. 1 = edge (deep red)
    stops = [(0, (255, 250, 210)), (0.25, (255, 214, 64)), (0.55, (255, 128, 24)), (0.8, (226, 50, 20)), (1, (120, 14, 20))]
    for (a, ca), (b, cb) in zip(stops, stops[1:]):
        if t <= b:
            k = (t - a) / (b - a)
            return tuple(int(ca[i] + (cb[i] - ca[i]) * k) for i in range(3))
    return stops[-1][1]

# ---------- pixel flame emblem ----------
C = 11                     # cell size in px
gw, gh = 38, 46
def tongue(x, y, cx, top, bot, w):
    # teardrop: narrow at top, round at bottom
    if y < top or y > bot: return 1e9
    t = (y - top) / (bot - top)
    half = w * (math.sin(t * math.pi * 0.62) ** 1.4)
    return abs(x - cx) / max(half, 1e-3)
field = np.full((gh, gw), 9.0)
for y in range(gh):
    for x in range(gw):
        d = min(
            tongue(x, y, 19 + 2.0*math.sin(y*0.18), 0, 45, 15),
            tongue(x, y, 9 - 1.5*math.sin(y*0.2), 13, 43, 7.5) * 1.05,
            tongue(x, y, 29 + 1.5*math.sin(y*0.22), 9, 43, 8) * 1.05,
        )
        # rounded base
        dy = (y - 33) / 13; dx = (x - 19) / 17.5
        d = min(d, math.sqrt(dx*dx + dy*dy) if y > 33 else 9)
        field[y, x] = d
emb = Image.new("RGBA", (gw*C, gh*C), (0, 0, 0, 0))
ed = ImageDraw.Draw(emb)
for y in range(gh):
    for x in range(gw):
        d = field[y, x]
        if d <= 1.0:
            # inner hot core pushed downward
            core = math.sqrt(((x-19)/9)**2 + ((y-35)/12)**2)
            t = min(1, 0.55*d + 0.45*min(1, core)) + random.uniform(-0.05, 0.05)
            t = max(0, min(1, t))
            col = grad(t)
            # dissolve: some edge cells drift away as embers
            if d > 0.82 and random.random() < 0.35: continue
            ed.rectangle([x*C, y*C, x*C+C-2, y*C+C-2], fill=col + (255,))
            ed.rectangle([x*C, y*C, x*C+C-2, y*C+1], fill=tuple(min(255, c+35) for c in col) + (255,))
# flying embers above
for _ in range(26):
    x = random.uniform(4, 34); y = random.uniform(-6, 12)
    if field[max(0,int(y)) if y>=0 else 0, int(x)] <= 1 and y > 0: continue
    s = random.choice([1, 1, 2])
    col = grad(random.uniform(0.15, 0.7))
    a = int(255 * random.uniform(0.5, 1))
    px, py = int(x*C), int((y+6)*C*0.6)
    ed.rectangle([px, py, px + s*C - 3, py + s*C - 3], fill=col + (a,))
# little "pixel face" negative space = two eye blocks for character
for ex in (15, 22):
    ed.rectangle([ex*C, 30*C, ex*C+C*2-2, 30*C+C*3-2], fill=(40, 8, 8, 255))
ed.rectangle([15*C, 37*C, 24*C-2, 37*C+C-2], fill=(40, 8, 8, 255))
ed.rectangle([14*C, 36*C, 15*C-2, 36*C+C-2], fill=(40, 8, 8, 255))
ed.rectangle([24*C, 36*C, 25*C-2, 36*C+C-2], fill=(40, 8, 8, 255))
P=130; e2=Image.new('RGBA',(emb.width+2*P,emb.height+2*P),(0,0,0,0)); e2.alpha_composite(emb,(P,P)); emb=e2
ex0, ey0 = 0, Ht - emb.height - 20

# ---------- wordmark ----------
font = ImageFont.truetype("title.ttf", 150)
font2 = ImageFont.truetype("title.ttf", 112)
txt = Image.new("L", (Wd, Ht), 0)
td = ImageDraw.Draw(txt)
tx = ex0 + emb.width - 90
td.text((tx, 230), "PIXEL", font=font, fill=255)
td.text((tx + 4, 410), "INFERNO", font=font2, fill=255)
mask = np.array(txt).astype(np.float32) / 255
# pixel-crumble the bottom of INFERNO
B = 12
ys, xs = np.nonzero(mask > 0.5)
ybot = ys.max(); ytop = ys.min()
for by in range(ytop, ybot + 1, B):
    for bx in range(xs.min(), xs.max() + 1, B):
        blk = mask[by:by+B, bx:bx+B]
        if blk.mean() < 0.05: continue
        depth = (by - (ybot - 40)) / 40
        if depth > 0 and random.random() < depth * 0.6:
            mask[by:by+B, bx:bx+B] = 0
# fire gradient fill (vertical) + horizontal heat shimmer
yy = np.linspace(0, 1, Ht)[:, None]
t = np.clip((yy - 0.12) / 0.75, 0, 1) * np.ones((1, Wd))
t = np.clip(t + 0.06*np.sin(np.arange(Wd)[None, :] * 0.03), 0, 1)
rgb = np.zeros((Ht, Wd, 3), np.float32)
lut = np.array([grad(i/255) for i in range(256)], np.float32)
idx = (np.clip(0.15 + t*0.75, 0, 1) * 255).astype(int)
rgb = lut[idx]
# outline + glow
m_img = Image.fromarray((mask*255).astype(np.uint8))
outline = m_img.filter(ImageFilter.MaxFilter(13))
glow = m_img.filter(ImageFilter.MaxFilter(9)).filter(ImageFilter.GaussianBlur(26))
glow_rgba = Image.new("RGBA", (Wd, Ht), (255, 90, 20, 0)); glow_rgba.putalpha(glow.point(lambda v: int(v*0.75)))
out.alpha_composite(glow_rgba)
ol = Image.new("RGBA", (Wd, Ht), (30, 6, 8, 255)); ol.putalpha(outline)
out.alpha_composite(ol)
# inner shadow offset (3D)
sh = Image.new("RGBA", (Wd, Ht), (110, 18, 14, 255)); sh.putalpha(m_img)
out.alpha_composite(sh, (0, 7))
fill = Image.fromarray(rgb.astype(np.uint8)).convert("RGBA"); fill.putalpha(m_img)
out.alpha_composite(fill)
# highlight on top edge of letters
hl = np.clip(mask - np.roll(mask, 5, axis=0), 0, 1)
hli = Image.new("RGBA", (Wd, Ht), (255, 255, 230, 0)); hli.putalpha(Image.fromarray((hl*190).astype(np.uint8)))
out.alpha_composite(hli)
# crumbled pixels falling below INFERNO
d = ImageDraw.Draw(out)
for _ in range(55):
    x = random.uniform(tx, xs.max()); y = random.uniform(ybot - 10, ybot + 90)
    s = random.choice([8, 10, 12])
    col = grad(random.uniform(0.3, 0.95)); a = int(255 * max(0.15, 1 - (y - ybot)/100))
    d.rectangle([x, y, x+s, y+s], fill=col + (a,))
# emblem glow + emblem
ea = emb.split()[3].filter(ImageFilter.GaussianBlur(30))
eg = Image.new("RGBA", emb.size, (255, 110, 20, 0)); eg.putalpha(ea.point(lambda v: int(v*0.8)))
out.alpha_composite(eg, (ex0, ey0)); out.alpha_composite(emb, (ex0, ey0))
# tagline
f3 = ImageFont.truetype("ui.ttf", 30)
d.text((tx + 8, 580), "BURN  EVERY  PIXEL", font=f3, fill=(255, 200, 150, 200))
bb = out.split()[3].point(lambda v: 255 if v>3 else 0).getbbox(); out = out.crop((max(0, bb[0]-20), max(0, bb[1]-20), min(Wd, bb[2]+20), min(Ht, bb[3]+20)))
out.save("logo.png")
# icon: emblem only, square-padded
ic = Image.new("RGBA", (max(emb.size),)*2, (0, 0, 0, 0)); ic.alpha_composite(emb, ((ic.width-emb.width)//2, (ic.height-emb.height)//2))
ic.resize((256, 256), Image.LANCZOS).save("icon.png")
print(out.size)
