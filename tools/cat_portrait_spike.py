"""Spike: composite a real Mewgenics cat from the game's own vector parts (no game art is stored).

Reads swfs/catparts.swf, swfs/familytree.swf and textures/palette.png from the installed resources.gpak,
draws one cat per row of a contact sheet and writes build/cat-portrait-spike.png. Findings: docs/cat-portrait-spike.md.
Python only, throwaway: the shipping version would be a C++ port that rasterizes on demand.
"""
import collections, io, struct, sys, zlib
from pathlib import Path
import numpy as np
from PIL import Image, ImageChops, ImageDraw

sys.path.insert(0, str(Path(__file__).resolve().parent))
from game_archive import GameArchive, game_directory
from build_sidebar_swf import read_tags, symbol_entries
import os


def raw(archive, name):
    offset, size = archive.entries[name]
    with archive.path.open('rb') as s:
        s.seek(archive.base + offset)
        return s.read(size)

def load_swf(data):
    sig = data[:3]
    body = data[8:]
    if sig == b'CWS': body = zlib.decompress(body)
    elif sig == b'ZWS': raise SystemExit('LZMA swf')
    nbits = body[0] >> 3
    start = (5 + nbits * 4 + 7) // 8 + 4  # rect + framerate(2) + framecount(2)
    return sig, body, start

TAGNAMES = {0:'End',1:'ShowFrame',2:'DefineShape',4:'PlaceObject',5:'RemoveObject',6:'DefineBits',9:'SetBackgroundColor',
 10:'DefineFont',11:'DefineText',12:'DoAction',14:'DefineSound',20:'DefineBitsLossless',21:'DefineBitsJPEG2',22:'DefineShape2',
 26:'PlaceObject2',28:'RemoveObject2',32:'DefineShape3',34:'DefineButton2',35:'DefineBitsJPEG3',36:'DefineBitsLossless2',37:'DefineEditText',
 39:'DefineSprite',43:'FrameLabel',46:'DefineMorphShape',48:'DefineFont2',56:'ExportAssets',59:'DoInitAction',69:'FileAttributes',
 70:'PlaceObject3',73:'DefineFontAlignZones',75:'DefineFont3',76:'SymbolClass',77:'Metadata',82:'DoABC',83:'DefineShape4',
 86:'DefineSceneAndFrameLabelData',87:'DefineBinaryData',88:'DefineFontName'}


class R:
    def __init__(s,d,p=0): s.d=d; s.p=p; s.bit=0
    def align(s): s.bit=0
    def u8(s): s.align(); v=s.d[s.p]; s.p+=1; return v
    def u16(s): s.align(); v=struct.unpack_from('<H',s.d,s.p)[0]; s.p+=2; return v
    def u32(s): s.align(); v=struct.unpack_from('<I',s.d,s.p)[0]; s.p+=4; return v
    def bits(s,n):
        v=0
        for _ in range(n):
            if s.bit==0: s.cur=s.d[s.p]; s.p+=1; s.bit=8
            s.bit-=1; v=(v<<1)|((s.cur>>s.bit)&1)
        return v
    def sbits(s,n):
        v=s.bits(n); return v-(1<<n) if n and v&(1<<(n-1)) else v
    def matrix(s):
        a=d=1.0;b=c=0.0
        if s.bits(1): n=s.bits(5); a=s.sbits(n)/65536; d=s.sbits(n)/65536
        if s.bits(1): n=s.bits(5); b=s.sbits(n)/65536; c=s.sbits(n)/65536
        n=s.bits(5); tx=s.sbits(n)/20; ty=s.sbits(n)/20
        s.align(); return (a,b,c,d,tx,ty)
    def cxform(s,alpha):
        has_add=s.bits(1); has_mul=s.bits(1); n=s.bits(4)
        mul=[256]*4; add=[0]*4
        if has_mul: mul=[s.sbits(n) for _ in range(4 if alpha else 3)]+([] if alpha else [256])
        if has_add: add=[s.sbits(n) for _ in range(4 if alpha else 3)]+([] if alpha else [0])
        s.align(); return mul,add
    def cstring(s):
        e=s.d.index(0,s.p); v=s.d[s.p:e].decode('utf-8','replace'); s.p=e+1; return v

def place2(b, v3=False):
    r=R(b); f=r.u8()
    f2=r.u8() if v3 else 0
    depth=r.u16(); out={'depth':depth}
    if v3 and f2&0x08: r.cstring()
    if f&2: out['char']=r.u16()
    if f&4: out['m']=r.matrix()
    if f&8: out['cx']=r.cxform(True)
    if f&16: out['ratio']=r.u16()
    if f&32: out['name']=r.cstring()
    if f&64: out['clip']=r.u16()
    out['move']=bool(f&1)
    return out

def sprite_tags(b):
    cid,frames=struct.unpack_from('<HH',b); res=[]
    for kind,body,full in read_tags(b,4):
        res.append((kind,body))
    return cid,frames,res

def load(data):
    sig,body,start=load_swf(data)
    syms={}; sprites={}; shapes={}; tags=[]
    for kind,b,full in read_tags(body,start):
        tags.append((kind,b))
        if kind==76: syms={n:c for c,n in symbol_entries(b)}
        elif kind==39: sprites[struct.unpack_from('<H',b)[0]]=b
        elif kind in (2,22,32,83): shapes[struct.unpack_from('<H',b)[0]]=(kind,b)
    return syms,sprites,shapes,tags

def dump(sprites,syms,cid,depth=0,maxdepth=3,names=None):
    inv={c:n for n,c in syms.items()}
    b=sprites[cid]; _,frames,tg=sprite_tags(b)
    print('  '*depth+f'sprite {cid} {inv.get(cid,"")} frames={frames}')
    frame=1
    for kind,body in tg:
        if kind in (26,70):
            p=place2(body,kind==70)
            ch=p.get('char'); 
            line='  '*(depth+1)+f'f{frame} place d={p["depth"]} char={ch} {"sprite" if ch in sprites else "shape" if ch else ""} name={p.get("name")}'
            if 'm' in p: line+=' m=('+','.join(f'{x:.2f}' for x in p['m'])+')'
            if 'cx' in p: line+=f' cx={p["cx"]}'
            if 'clip' in p: line+=f' clip={p["clip"]}'
            print(line)
            if ch in sprites and depth<maxdepth and frame<=1: dump(sprites,syms,ch,depth+2,maxdepth)
        elif kind==1: frame+=1
        elif kind==43: print('  '*(depth+1)+'label',body[:-1].decode('utf-8','replace'))
        elif kind==12: print('  '*(depth+1)+'DoAction',len(body))


def parse_shape(kind, b):
    r = R(b); r.u16()                       # character id
    n = r.bits(5)
    for _ in range(4): r.sbits(n)
    r.align()
    if kind == 83:
        n = r.bits(5)
        for _ in range(4): r.sbits(n)
        r.align(); r.u8()
    rgba = kind in (32, 83)
    def color():
        c = [r.u8(), r.u8(), r.u8()]
        c.append(r.u8() if rgba else 255)
        return tuple(c)
    def fillstyles():
        cnt = r.u8()
        if cnt == 255 and kind != 2: cnt = r.u16()
        out = []
        for _ in range(cnt):
            t = r.u8()
            if t == 0: out.append(('solid', color()))
            elif t in (0x10, 0x12, 0x13):
                m = r.matrix(); ns = r.u8() & 15
                stops = []
                for _ in range(ns):
                    ratio = r.u8(); stops.append((ratio, color()))
                if t == 0x13: r.u16()
                out.append(('grad', t, m, stops))
            elif 0x40 <= t <= 0x43:
                bid = r.u16(); m = r.matrix(); out.append(('bitmap', bid, m))
            else: raise ValueError(f'fill type {t:#x}')
        return out
    def linestyles():
        cnt = r.u8()
        if cnt == 255: cnt = r.u16()
        out = []
        for _ in range(cnt):
            if kind == 83:
                w = r.u16(); f1 = r.u8(); f2 = r.u8()
                if (f1 >> 6) & 3 == 2: r.u16()
                if f2 & 8: out.append((w, fillstyles()[0] if False else ('fill',)))  # unsupported detail
                else: out.append((w, color()))
            else:
                w = r.u16(); out.append((w, color()))
        return out
    fills = fillstyles(); r.align(); lines = linestyles()
    fb = r.bits(4); lb = r.bits(4)
    groups = {}            # (styleset id, index) -> edges
    stylesets = [fills]; cur = 0
    f0 = f1 = 0; pos = (0, 0); edges = {}
    def emit(a, b):
        if f0: edges.setdefault((cur, f0), []).append((b, a))
        if f1: edges.setdefault((cur, f1), []).append((a, b))
    while True:
        if r.bits(1):
            if r.bits(1):
                n = r.bits(4) + 2
                if r.bits(1): dx = r.sbits(n); dy = r.sbits(n)
                elif r.bits(1): dx = 0; dy = r.sbits(n)
                else: dx = r.sbits(n); dy = 0
                p1 = (pos[0] + dx, pos[1] + dy); emit(pos, p1); pos = p1
            else:
                n = r.bits(4) + 2
                c = (pos[0] + r.sbits(n), pos[1] + r.sbits(n))
                p1 = (c[0] + r.sbits(n), c[1] + r.sbits(n))
                prev = pos
                for i in range(1, 9):
                    t = i / 8
                    q = ((1-t)**2*pos[0]+2*(1-t)*t*c[0]+t*t*p1[0], (1-t)**2*pos[1]+2*(1-t)*t*c[1]+t*t*p1[1])
                    q = (round(q[0]), round(q[1])) if i == 8 else q
                    emit(prev, q); prev = q
                pos = p1
        else:
            fl = r.bits(5)
            if not fl: break
            if fl & 1:
                n = r.bits(5); pos = (r.sbits(n), r.sbits(n))
            if fl & 2: f0 = r.bits(fb)
            if fl & 4: f1 = r.bits(fb)
            if fl & 8: r.bits(lb)
            if fl & 16:
                r.align(); nf = fillstyles(); r.align(); linestyles()
                stylesets.append(nf); cur = len(stylesets) - 1
                fb = r.bits(4); lb = r.bits(4)
                f0 = f1 = 0
    out = []
    for (ss, idx), segs in edges.items():
        out.append((stylesets[ss][idx - 1], chain(segs)))
    return out

def chain(segs):
    by = {}
    for i, (a, b) in enumerate(segs):
        by.setdefault((round(a[0]), round(a[1])), []).append(i)
    used = [False] * len(segs); loops = []
    for i in range(len(segs)):
        if used[i]: continue
        used[i] = True; pts = [segs[i][0], segs[i][1]]; start = (round(pts[0][0]), round(pts[0][1]))
        while True:
            end = (round(pts[-1][0]), round(pts[-1][1]))
            if end == start and len(pts) > 2: break
            nxt = next((j for j in by.get(end, []) if not used[j]), None)
            if nxt is None: break
            used[nxt] = True; pts.append(segs[nxt][1])
        loops.append(pts)
    return loops

class Doc:
    def __init__(s, data):
        s.syms, s.sprites, s.shapes, s.tags = load(data)
        s.bitmaps = {}; s.cache = {}
    def shape(s, cid):
        if cid not in s.cache:
            k, b = s.shapes[cid]; s.cache[cid] = parse_shape(k, b)
        return s.cache[cid]
    def display(s, cid, frame):
        """display list at 1-based frame: depth -> dict"""
        _, frames, tg = sprite_tags(s.sprites[cid])
        dl = {}; f = 1
        for kind, body in tg:
            if kind in (26, 70):
                p = place2(body, kind == 70); d = p['depth']
                if p['move'] and 'char' not in p and d in dl:
                    dl[d] = {**dl[d], **{k: v for k, v in p.items() if k != 'move'}}
                else: dl[d] = p
            elif kind in (5, 28):
                dl.pop(struct.unpack_from('<H', body, 0 if kind == 28 else 2)[0], None)
            elif kind == 1:
                if f >= frame: break
                f += 1
        return dl

def mat_mul(a, b):  # a applied after b : a*b
    return (a[0]*b[0]+a[2]*b[1], a[1]*b[0]+a[3]*b[1], a[0]*b[2]+a[2]*b[3], a[1]*b[2]+a[3]*b[3],
            a[0]*b[4]+a[2]*b[5]+a[4], a[1]*b[4]+a[3]*b[5]+a[5])

def fill_color(style, cx):
    if style[0] == 'solid': c = style[1]
    elif style[0] == 'grad': c = style[3][len(style[3])//2][1]
    else: c = (200, 0, 200, 255)
    mul, add = cx
    return tuple(max(0, min(255, (c[i]*mul[i])//256 + add[i])) for i in range(4))

class Canvas:
    def __init__(s, w, h, scale, ox, oy, ss=2):
        s.w, s.h, s.scale, s.ox, s.oy, s.ss = w, h, scale, ox, oy, ss
        s.img = np.zeros((h, w, 4), np.float32)
    def draw_shape(s, doc, cid, m, cx):
        for style, loops in doc.shape(cid):
            col = fill_color(style, cx)
            mask = None
            for pts in loops:
                if len(pts) < 3: continue
                tp = [((m[0]*x+m[2]*y+m[4]) , (m[1]*x+m[3]*y+m[5])) for x, y in ((p[0]/20, p[1]/20) for p in pts)]
                poly = [((x*s.scale+s.ox)*s.ss, (y*s.scale+s.oy)*s.ss) for x, y in tp]
                lm = Image.new('1', (s.w*s.ss, s.h*s.ss), 0)
                ImageDraw.Draw(lm).polygon(poly, fill=1)
                mask = lm if mask is None else ImageChops.logical_xor(mask, lm)
            if mask is None: continue
            a = np.asarray(mask.convert('L').resize((s.w, s.h), Image.BOX), np.float32) / 255 * (col[3] / 255)
            for i in range(3):
                s.img[..., i] = s.img[..., i] * (1 - a) + col[i] * a * 1.0 if False else s.img[..., i]*(1-a) + col[i]*a
            s.img[..., 3] = s.img[..., 3] * (1 - a) + a
    def draw(s, doc, cid, frame, m, cx, depth=0):
        if cid in doc.shapes: return s.draw_shape(doc, cid, m, cx)
        if cid not in doc.sprites or depth > 10: return
        for d in sorted(doc.display(cid, frame)):
            p = doc.display(cid, frame)[d]
            if 'char' not in p: continue
            cm = p.get('m', (1, 0, 0, 1, 0, 0)); pcx = p.get('cx')
            ncx = cx
            if pcx:
                mul, add = pcx
                ncx = ([cx[0][i]*mul[i]//256 for i in range(4)], [cx[1][i]+add[i] for i in range(4)])
            s.draw(doc, p['char'], p.get('frame', 1), mat_mul(m, cm), ncx, depth + 1)
    def image(s):
        a = np.clip(s.img, 0, 255).astype(np.uint8)
        a[..., 3] = np.clip(s.img[..., 3] * 255, 0, 255).astype(np.uint8)
        # un-premultiply is skipped: colors were blended in non-premultiplied fashion
        return Image.fromarray(a, 'RGBA')

IDENT = (1, 0, 0, 1, 0, 0); CX0 = ([256]*4, [0]*4)


class Ctx:
    def __init__(s, palette_row, name_frames=None, replace=None):
        s.pal = palette_row; s.names = name_frames or {}; s.replace = replace or {}

def pal_color(ctx, c):
    r, g, b, a = c
    if ctx.pal is not None and r == g == b and r % 17 == 0 and r != 0:
        pr = ctx.pal[r // 17]; return (pr[0], pr[1], pr[2], a)
    return c

def draw_shape(cv, doc, cid, m, cx, ctx, clip_mask=None):
    for style, loops in doc.shape(cid):
        col = fill_color(style, cx) if False else None
        c = style[1] if style[0] == 'solid' else style[3][len(style[3])//2][1] if style[0] == 'grad' else (200, 0, 200, 255)
        c = pal_color(ctx, c)
        mul, add = cx
        col = tuple(max(0, min(255, (c[i]*mul[i])//256 + add[i])) for i in range(4))
        mask = None
        for pts in loops:
            if len(pts) < 3: continue
            poly = []
            for x, y in pts:
                x /= 20; y /= 20
                X = m[0]*x + m[2]*y + m[4]; Y = m[1]*x + m[3]*y + m[5]
                poly.append(((X*cv.scale+cv.ox)*cv.ss, (Y*cv.scale+cv.oy)*cv.ss))
            lm = Image.new('1', (cv.w*cv.ss, cv.h*cv.ss), 0)
            ImageDraw.Draw(lm).polygon(poly, fill=1)
            mask = lm if mask is None else ImageChops.logical_xor(mask, lm)
        if mask is None: continue
        a = np.asarray(mask.convert('L').resize((cv.w, cv.h), Image.BOX), np.float32) / 255 * (col[3] / 255)
        if clip_mask is not None: a = a * clip_mask
        for i in range(3): cv.img[..., i] = cv.img[..., i] * (1 - a) + col[i] * a
        cv.img[..., 3] = cv.img[..., 3] * (1 - a) + a

def shape_alpha(cv, doc, cid, m):
    t = Canvas(cv.w, cv.h, cv.scale, cv.ox, cv.oy, cv.ss)
    draw_shape(t, doc, cid, m, CX0, Ctx(None))
    return t.img[..., 3]

def mask_alpha(cv, doc, cid, frame, m, ctx, depth):
    if cid in doc.shapes: return shape_alpha(cv, doc, cid, m)
    t = Canvas(cv.w, cv.h, cv.scale, cv.ox, cv.oy, cv.ss)
    draw(t, doc, cid, frame, m, CX0, ctx, depth)
    return t.img[..., 3]

def draw(cv, doc, cid, frame, m, cx, ctx, depth=0):
    if cid in doc.shapes: return draw_shape(cv, doc, cid, m, cx, ctx)
    if cid not in doc.sprites or depth > 12: return
    dl = doc.display(cid, frame)
    depths = sorted(dl); i = 0
    while i < len(depths):
        d = depths[i]; p = dl[d]; i += 1
        if 'char' not in p: continue
        cm = p.get('m', IDENT); nm = mat_mul(m, cm)
        ncx = cx
        if p.get('cx'):
            mul, add = p['cx']
            ncx = ([cx[0][k]*mul[k]//256 for k in range(4)], [cx[1][k]+add[k] for k in range(4)])
        ch = p['char']
        if p.get('clip'):
            ma = mask_alpha(cv, doc, ch, 1, nm, ctx, depth + 1)
            inner = Canvas(cv.w, cv.h, cv.scale, cv.ox, cv.oy, cv.ss)
            while i < len(depths) and depths[i] <= p['clip']:
                q = dl[depths[i]]; i += 1
                if 'char' not in q: continue
                qm = mat_mul(m, q.get('m', IDENT)); qcx = cx
                if q.get('cx'):
                    mul, add = q['cx']; qcx = ([cx[0][k]*mul[k]//256 for k in range(4)], [cx[1][k]+add[k] for k in range(4)])
                draw(inner, doc, q['char'], ctx.names.get(q.get('name'), 1), qm, qcx, ctx, depth + 1)
            for k in range(4): inner.img[..., k] *= ma
            cv.img[...] = cv.img * (1 - inner.img[..., 3:4]) + inner.img
            continue
        if p.get('name') in ctx.replace:
            ctx.replace[p['name']](cv, nm, ctx); continue
        frame_for_child = ctx.names.get(p.get('name'), 1)
        draw(cv, doc, ch, frame_for_child, nm, ncx, ctx, depth + 1)

def to_image(cv):
    rgb = cv.img[..., :3]; a = cv.img[..., 3:4]
    out = np.where(a > 1e-4, rgb / np.maximum(a, 1e-4), 0)
    arr = np.concatenate([np.clip(out, 0, 255), np.clip(a * 255, 0, 255)], axis=-1).astype(np.uint8)
    return Image.fromarray(arr, 'RGBA')

_archive = GameArchive(game_directory() / 'resources.gpak')
CP = Doc(raw(_archive, 'swfs/catparts.swf'))
FT = Doc(raw(_archive, 'swfs/familytree.swf'))
_palette = Image.open(io.BytesIO(raw(_archive, 'textures/palette.png'))).convert('RGB')
ROWS = [[_palette.getpixel((x, y)) for x in range(16)] for y in range(256)]

def rig_slots():
    cid = FT.syms['familytree_fla.cat_6']
    out = []
    for d, p in sorted(FT.display(cid, 1).items()):
        out.append((d, p['name'], p['m']))
    return out

def part(cv, name, frame, m, ctx):
    draw(cv, CP, CP.syms[name], frame, m, CX0, ctx, 1)

def draw_head(cv, ids, m, ctx):
    seen = set()
    def once(name, fn):
        def run(cv, pm, ctx):
            if name in seen: return
            seen.add(name); fn(cv, pm, ctx)
        return run
    def ear(cv, pm, ctx): part(cv, 'CatEar', ids['ear'], pm, ctx)
    def eye(cv, pm, ctx):
        part(cv, 'CatEye', ids['eye'], pm, ctx); part(cv, 'CatEyebrow', ids['brow'], pm, ctx)
    def mouth(cv, pm, ctx): part(cv, 'CatMouth', ids['mouth'], (1, 0, 0, 1, pm[4], pm[5]), ctx)
    rep = {'lear': once('lear', ear), 'rear': once('rear', ear), 'leye': once('leye', eye), 'reye': once('reye', eye),
           'mouth': once('mouth', mouth), 'ahead': lambda *a: None, 'aneck': lambda *a: None, 'aface': lambda *a: None}
    hctx = Ctx(ctx.pal, ctx.names, rep)
    draw(cv, CP, CP.syms['CatHeadPlacements'], ids['head'], m, CX0, hctx, 1)

def render_cat(ids, size=420, scale=1.9, row=5):
    cv = Canvas(size, size, scale, size / 2, size * .55)
    ctx = Ctx(ROWS[row], {'tex': ids['tex']})
    for d, name, m in rig_slots():
        if name == 'tail': part(cv, 'CatTail', ids['tail'], m, ctx)
        elif name in ('leg1', 'leg2', 'arm1', 'arm2'): part(cv, 'CatLeg', ids['leg'], m, ctx)
        elif name == 'body': part(cv, 'CatBody', ids['body'], m, ctx)
        elif name == 'head': draw_head(cv, ids, m, ctx)
    return to_image(cv)


def main():
    base = dict(body=1, head=1, tail=1, leg=1, ear=1, eye=1, brow=1, mouth=1, tex=1)
    looks = [({}, 5), ({'body': 300, 'tail': 20}, 12), ({'head': 12, 'ear': 8, 'eye': 5, 'tex': 7}, 20),
             ({'head': 30, 'body': 44, 'leg': 9, 'mouth': 6, 'tex': 50}, 30),
             ({'body': 303, 'head': 200, 'ear': 100, 'tail': 100}, 2), ({'tex': 100, 'body': 7, 'head': 7}, 40),
             ({'body': 120, 'head': 120, 'leg': 120, 'tail': 120, 'ear': 120, 'eye': 120, 'mouth': 120, 'tex': 120}, 9),
             ({'body': 250, 'head': 250, 'leg': 250, 'tail': 250, 'ear': 250, 'eye': 250, 'mouth': 250, 'tex': 249}, 15)]
    sheet = Image.new('RGBA', (420 * 4, 420 * 2), (236, 232, 222, 255))
    for i, (override, row) in enumerate(looks):
        sheet.alpha_composite(render_cat({**base, **override}, row=row), ((i % 4) * 420, (i // 4) * 420))
    target = Path(__file__).resolve().parents[1] / 'build' / 'cat-portrait-spike.png'
    target.parent.mkdir(exist_ok=True)
    sheet.convert('RGB').save(target)
    print('Wrote', target)


if __name__ == '__main__':
    main()
