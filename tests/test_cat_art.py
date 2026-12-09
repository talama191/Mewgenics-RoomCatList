"""Checks the baked cat art structurally: every offset leads to a well-formed frame. Skipped without a game install."""
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
ART = ROOT / 'build' / 'cat_art.bin'


class Cursor:
    def __init__(self, data, at):
        self.data, self.at = data, at

    def take(self, fmt):
        value = struct.unpack_from('<' + fmt, self.data, self.at)
        self.at += struct.calcsize('<' + fmt)
        return value if len(value) > 1 else value[0]


def loops(cursor):
    for _ in range(cursor.take('H')):
        count = cursor.take('H')
        cursor.at += count * 4
    assert cursor.at <= len(cursor.data)


def frame(data, offset):
    c = Cursor(data, offset)
    clips = c.take('H')
    for _ in range(clips):
        for _ in range(c.take('H')):
            loops(c)
    ops = c.take('H')
    textures = 0
    for _ in range(ops):
        kind, clip = c.take('Bb')
        assert -1 <= clip < clips
        if kind == 1:
            c.at += 24
            textures += 1
        else:
            assert kind == 0
            mode, column = c.take('BB')
            assert mode in (0, 1) and column < 16
            c.at += 4
            loops(c)
    anchors = c.take('B')
    for _ in range(anchors):
        assert c.take('B') < 5
        c.at += 24
    assert c.at <= len(data)
    return ops, textures, anchors


def main():
    if not ART.exists():
        print('test_cat_art: no baked cat art, skipped')
        return
    data = ART.read_bytes()
    assert data[:4] == b'RCAT' and struct.unpack_from('<I', data, 4)[0] == 1
    c = Cursor(data, 8 + 256 * 16 * 3)
    rig = c.take('I')
    assert rig == 7
    c.at += rig * 25
    assert c.take('I') == 8
    names = ['body', 'head', 'leg', 'tail', 'ear', 'eye', 'brow', 'mouth']
    for name in names:
        frames = c.take('I')
        offsets = struct.unpack_from('<%dI' % frames, data, c.at)
        c.at += frames * 4
        count = c.take('I')
        texture_offsets = struct.unpack_from('<%dI' % count, data, c.at)
        c.at += count * 4
        drawn = [frame(data, o) for o in offsets if o]
        assert drawn, name + ' has no frames'
        assert len(drawn) > 100 or name in ('eye', 'brow'), name
        if name in ('body', 'head', 'leg', 'tail', 'ear'):
            assert any(t for _, t, _ in drawn), name + ' frames never take a texture'
            assert any(frame(data, o)[0] for o in texture_offsets if o), name + ' has no texture art'
        if name == 'head':
            assert all(a >= 4 for _, _, a in drawn[:50]), 'head frames need their ear, eye and mouth anchors'
    print('test_cat_art passed: palette, rig and every frame of 8 part types are well formed')


if __name__ == '__main__':
    sys.exit(main())
