"""Bake the cat part art from the installed game into build/cat_art.bin (never tracked).

The mod draws the selected cat's portrait itself, from the same vector parts the game uses:
swfs/catparts.swf holds one sprite per part type whose frame number is the part id, and
textures/palette.png maps the grey fills (multiples of 17) to the cat's fur colours.
Every frame is flattened here to polygons so the DLL only needs a small rasterizer.

File layout (little endian), read by src/cat_portrait.cpp:
    "RCAT", u32 version, u8 palette[256][16][3], u32 rigCount, rig (u8 slot, f32 matrix[6]) in paint order,
    u32 typeCount, then per type:
    u32 frameCount, u32 frameOffset[frameCount], u32 textureCount, u32 textureOffset[textureCount]
    Offsets are absolute and 0 means an empty frame. A frame blob is
    u16 clipCount, clips (u16 regionCount, regions (u16 loopCount, loops (u16 n, i16 xy[2n] in 1/20 px))),
    u16 opCount, ops, u8 anchorCount, anchors.
    Fill op:  u8 0, i8 clip, u8 mode (0 literal, 1 palette column), u8 column, u8 rgba[4], u16 loopCount, loops.
    Tex op:   u8 1, i8 clip, f32 matrix[6]   (draws the texture frame of the cat inside the clip)
    Anchor:   u8 kind (0 lear, 1 rear, 2 leye, 3 reye, 4 mouth), f32 matrix[6]
"""
import io
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

ROOT = Path(__file__).resolve().parents[1]
OUTPUT = ROOT / 'build' / 'cat_art.bin'
VERSION = 1
TYPES = ['CatBody', 'CatHeadPlacements', 'CatLeg', 'CatTail', 'CatEar', 'CatEye', 'CatEyebrow', 'CatMouth']
HIDDEN = {'scars', 'aux', 'greyhair', 'wrinkles', 'ahead', 'aneck', 'aface'}
RIG_SLOTS = ['tail', 'leg2', 'arm2', 'body', 'leg1', 'arm1', 'head']
ANCHORS = {'lear': 0, 'rear': 1, 'leye': 2, 'reye': 3, 'mouth': 4}
IDENT = (1.0, 0.0, 0.0, 1.0, 0.0, 0.0)
CX0 = ([256] * 4, [0] * 4)


class Baker:
    def __init__(self, doc, palette_rows):
        self.doc = doc
        self.palette = palette_rows
        self.tinted_greys = 0
        self.nested_clips = 0

    def region(self, cid, m):
        """Union of every fill of a clip mask, as even-odd loop sets."""
        out = []
        if cid in self.doc.shapes:
            for _, loops in self.doc.shape(cid):
                out.append(self.loops(loops, m))
        elif cid in self.doc.sprites:
            for child in self.doc.display(cid, 1).values():
                if 'char' in child:
                    out.extend(self.region(child['char'], self.mul(m, child.get('m', IDENT))))
        return [r for r in out if r]

    @staticmethod
    def mul(a, b):
        return (a[0]*b[0]+a[2]*b[1], a[1]*b[0]+a[3]*b[1], a[0]*b[2]+a[2]*b[3], a[1]*b[2]+a[3]*b[3],
                a[0]*b[4]+a[2]*b[5]+a[4], a[1]*b[4]+a[3]*b[5]+a[5])

    @staticmethod
    def loops(loops, m):
        result = []
        for pts in loops:
            if len(pts) < 3:
                continue
            poly = []
            for x, y in pts:
                x /= 20
                y /= 20
                poly.append((round((m[0]*x + m[2]*y + m[4]) * 20), round((m[1]*x + m[3]*y + m[5]) * 20)))
            result.append(poly)
        return result

    def colour(self, style, cx):
        if style[0] == 'solid':
            c = style[1]
        elif style[0] == 'grad':
            c = style[3][len(style[3]) // 2][1]
        else:
            c = (200, 0, 200, 255)
        r, g, b, a = c
        mul, add = cx
        grey = r == g == b and r % 17 == 0 and r != 0
        tinted = cx != CX0
        if grey and not tinted:
            return (1, r // 17, 0, 0, 0, a)
        if grey:
            self.tinted_greys += 1
        return (0, 0) + tuple(max(0, min(255, (c[i] * mul[i]) // 256 + add[i])) for i in range(4))[:3] + (
            max(0, min(255, (a * mul[3]) // 256 + add[3])),)

    def flatten(self, cid, frame, m, cx, out, clip=-1, clips=None, anchors=None, depth=0):
        """Append the fills of a sprite frame (or shape) to out as ('fill'|'tex', clip, ...)."""
        doc = self.doc
        if cid in doc.shapes:
            for style, loops in doc.shape(cid):
                polys = self.loops(loops, m)
                if polys:
                    out.append(('fill', clip, self.colour(style, cx), polys))
            return
        if cid not in doc.sprites or depth > 12:
            return
        dl = doc.display(cid, frame)
        depths = sorted(dl)
        i = 0
        clip_until = 0
        base_clip = clip
        while i < len(depths):
            d = depths[i]
            p = dl[d]
            i += 1
            if clip_until and d > clip_until:
                clip, clip_until = base_clip, 0
            if 'char' not in p:
                continue
            nm = self.mul(m, p.get('m', IDENT))
            ncx = cx
            if p.get('cx'):
                mu, ad = p['cx']
                ncx = ([cx[0][k] * mu[k] // 256 for k in range(4)], [cx[1][k] + ad[k] for k in range(4)])
            name = p.get('name')
            if p.get('clip'):
                if clip != -1 and clip_until == 0 and base_clip != -1:
                    self.nested_clips += 1
                clips.append(self.region(p['char'], nm))
                clip, clip_until = len(clips) - 1, p['clip']
                continue
            if name in ANCHORS and anchors is not None:
                if ANCHORS[name] not in anchors:
                    anchors[ANCHORS[name]] = nm
                continue
            if name in HIDDEN:
                continue
            if name == 'tex':
                out.append(('tex', clip, nm))
                continue
            self.flatten(p['char'], 1, nm, ncx, out, clip, clips, anchors, depth + 1)

    def frame_blob(self, cid, frame, with_anchors=False):
        out, clips, anchors = [], [], {}
        self.flatten(cid, frame, IDENT, CX0, out, -1, clips, anchors if with_anchors else None)
        if not out and not anchors:
            return None
        return encode_frame(out, clips, anchors)

    def texture_blob(self, cid, frame):
        out, clips = [], []
        self.flatten(cid, frame, IDENT, CX0, out, -1, clips)
        return encode_frame(out, clips, {}) if out else None


def u16(value):
    return struct.pack('<H', value)


def encode_loops(polys):
    blob = u16(len(polys))
    for poly in polys:
        blob += u16(len(poly)) + struct.pack('<%dh' % (len(poly) * 2), *[v for xy in poly for v in xy])
    return blob


def encode_frame(ops, clips, anchors):
    blob = u16(len(clips))
    for regions in clips:
        blob += u16(len(regions)) + b''.join(encode_loops(region) for region in regions)
    blob += u16(len(ops))
    for op in ops:
        if op[0] == 'fill':
            _, clip, (mode, column, r, g, b, a), polys = op
            blob += struct.pack('<BbBBBBBB', 0, clip, mode, column, r, g, b, a) + encode_loops(polys)
        else:
            blob += struct.pack('<Bb6f', 1, op[1], *op[2])
    blob += struct.pack('<B', len(anchors))
    for kind, m in sorted(anchors.items()):
        blob += struct.pack('<B6f', kind, *m)
    return blob


def bake(doc, palette_rows, rig):
    baker = Baker(doc, palette_rows)
    header = b'RCAT' + struct.pack('<I', VERSION)
    for row in palette_rows:
        for column in range(16):
            header += bytes(row[column][:3])
    header += struct.pack('<I', len(rig))
    for name, m in rig:
        header += struct.pack('<B6f', RIG_SLOTS.index(name), *m)
    tables = []
    for name in TYPES:
        cid = doc.syms[name]
        from cat_portrait_spike import sprite_tags
        frames = sprite_tags(doc.sprites[cid])[1]
        parts = [baker.frame_blob(cid, f, with_anchors=(name == 'CatHeadPlacements')) for f in range(1, frames + 1)]
        # Every part type shares the texture sprite of its first non-empty frame.
        tex_char = None
        probe = doc.display(cid, 1)
        for child in probe.values():
            if child.get('name') == 'tex':
                tex_char = child['char']
        textures = []
        if tex_char is not None:
            count = sprite_tags(doc.sprites[tex_char])[1]
            textures = [baker.texture_blob(tex_char, f) for f in range(1, count + 1)]
        tables.append((parts, textures))
    cursor = len(header) + 4
    for parts, textures in tables:
        cursor += 4 + 4 * len(parts) + 4 + 4 * len(textures)
    index = struct.pack('<I', len(TYPES))
    body = io.BytesIO()
    seen = {}
    for parts, textures in tables:
        offsets = []
        for group in (parts, textures):
            group_offsets = []
            for blob in group:
                if blob is None:
                    group_offsets.append(0)
                    continue
                if blob not in seen:
                    seen[blob] = cursor + body.tell()
                    body.write(blob)
                group_offsets.append(seen[blob])
            offsets.append(group_offsets)
        index += struct.pack('<I', len(parts)) + struct.pack('<%dI' % len(parts), *offsets[0])
        index += struct.pack('<I', len(textures)) + struct.pack('<%dI' % len(textures), *offsets[1])
    assert len(index) + len(header) == cursor
    return header + index + body.getvalue(), baker, tables


def main():
    try:
        import cat_portrait_spike as spike
    except Exception as error:  # No game install: the card keeps its drawn figure.
        print('Cat art skipped:', error)
        OUTPUT.unlink(missing_ok=True)
        return
    rig = [(name, m) for _, name, m in spike.rig_slots()]
    data, baker, tables = bake(spike.CP, spike.ROWS, rig)
    OUTPUT.parent.mkdir(exist_ok=True)
    OUTPUT.write_bytes(data)
    sizes = ', '.join('%s %d frames %d textures' % (n, len(p), len(t)) for n, (p, t) in zip(TYPES, tables))
    print('Wrote %s (%d KB): %s' % (OUTPUT.name, len(data) // 1024, sizes))
    print('tinted grey fills: %d, nested clips: %d' % (baker.tinted_greys, baker.nested_clips))


if __name__ == '__main__':
    main()
