"""A Battle character model file (xxxMDL.PRS) as the Dreamcast's: the same
layout (a list of s32 slot, u32 object offset, ended by slot -1, then chunk
objects, models and their vertex and polygon chunks, every pointer an
offset from the file's start), each field from big-endian, in place.

    python3 -I tools/battle/mdlfile.py IN OUT [--info]

player.c's model_file_read reads the result. Battle's chunk lists are the
Dreamcast's chunk types; --info prints the types each model uses, to check
a file against the Dreamcast's own (EWALK1MDL is on both discs).
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from gvm import load_prs  # noqa: E402

OBJECT_WORDS = 13  # NJS_CNK_OBJECT: evalflags, model, pos[3], ang[3], scl[3], child, sibling
MODEL_WORDS = 6    # NJS_CNK_MODEL: vlist, plist, center[3], r


class Swapper:
    def __init__(self, data):
        self.src = data
        self.out = bytearray(data)
        self.done = set()
        self.kinds = []

    def u32(self, at):
        return struct.unpack_from('>I', self.src, at)[0]

    def u16(self, at):
        return struct.unpack_from('>H', self.src, at)[0]

    def swap32(self, at, count=1):
        for i in range(count):
            a = at + i * 4
            self.out[a:a + 4] = self.src[a:a + 4][::-1]

    def swap16(self, at, count=1):
        for i in range(count):
            a = at + i * 2
            self.out[a:a + 2] = self.src[a:a + 2][::-1]

    def valid(self, at):
        return 0 < at < len(self.src)

    def object(self, at):
        while self.valid(at) and ('o', at) not in self.done:
            self.done.add(('o', at))
            self.swap32(at, OBJECT_WORDS)
            model = self.u32(at + 4)
            if self.valid(model):
                self.model(model)
            child, sibling = self.u32(at + 44), self.u32(at + 48)
            if self.valid(child):
                self.object(child)
            at = sibling

    def model(self, at):
        if ('m', at) in self.done:
            return
        self.done.add(('m', at))
        self.swap32(at, MODEL_WORDS)
        vlist, plist = self.u32(at), self.u32(at + 4)
        vertex_kinds, poly_kinds = [], []
        if self.valid(vlist):
            self.vertices(vlist, vertex_kinds)
        if self.valid(plist):
            self.polygons(plist, poly_kinds)
        self.kinds.append((at, vertex_kinds, poly_kinds))

    def vertices(self, at, kinds):
        if ('v', at) in self.done:
            return
        self.done.add(('v', at))
        while True:
            head = self.u32(at)
            self.swap32(at)
            kinds.append(head & 0xff)
            if head & 0xff == 0xff:
                return
            size = head >> 16
            self.swap32(at + 4, size)
            at += 4 + size * 4

    def polygons(self, at, kinds):
        if ('p', at) in self.done:
            return
        self.done.add(('p', at))
        while True:
            head = self.u16(at)
            kind = head & 0xff
            self.swap16(at)
            kinds.append(kind)
            at += 2
            if kind == 0xff:
                return
            if kind == 0 or 1 <= kind <= 7:
                continue
            if kind in (8, 9):
                self.swap16(at)
                at += 2
                continue
            size = self.u16(at)
            self.swap16(at, size + 1)
            if 16 <= kind <= 31:
                # colours are 32-bit, the high half first: the Dreamcast's
                # take the low half first
                for i in range(0, size - 1, 2):
                    a = at + 2 + i * 2
                    lo, hi = self.out[a:a + 2], self.out[a + 2:a + 4]
                    self.out[a:a + 2], self.out[a + 2:a + 4] = hi, lo
            at += 2 + size * 2


def convert(data):
    s = Swapper(data)
    at = 0
    while True:
        slot, obj = struct.unpack_from('>iI', data, at)
        s.swap32(at, 2)
        at += 8
        if slot == -1:
            break
        if s.valid(obj):
            s.object(obj)
    return bytes(s.out), s


def main(argv):
    data = load_prs(argv[1])
    out, s = convert(data)
    Path(argv[2]).write_bytes(out)
    if '--info' in argv:
        for at, v, p in sorted(s.kinds):
            print(hex(at), 'vertex', sorted(set(v)), 'poly', sorted(set(p)))


if __name__ == '__main__':
    main(sys.argv)


# ---- grafting parts of one converted file onto another --------------------

def _u32(d, a):
    return struct.unpack_from('<I', d, a)[0]


def _slots(d):
    out, at = [], 0
    while True:
        slot, obj = struct.unpack_from('<iI', d, at)
        if slot == -1:
            return out
        out.append((slot, obj))
        at += 8


def _chunk_end(d, at, poly):
    """the offset past a vertex (poly False) or polygon chunk list"""
    if not poly:
        while True:
            head = _u32(d, at)
            at += 4
            if head & 0xff == 0xff:
                return at
            at += (head >> 16) * 4
    while True:
        kind = struct.unpack_from('<H', d, at)[0] & 0xff
        at += 2
        if kind == 0xff:
            return at
        if kind == 0 or 1 <= kind <= 7:
            continue
        if kind in (8, 9):
            at += 2
            continue
        at += 2 + struct.unpack_from('<H', d, at)[0] * 2


def _path(d, root, target):
    """target's path of child / sibling steps from root, or None"""
    def walk(o, path):
        k = 0
        while o:
            if o == target:
                return path + (k,)
            c = _u32(d, o + 44)
            if c:
                found = walk(c, path + (k,))
                if found:
                    return found
            o = _u32(d, o + 48)
            k += 1
        return None
    return walk(root, ())


def _follow(d, root, path):
    o = root
    for depth, k in enumerate(path):
        if depth:
            o = _u32(d, o + 44)
        for _ in range(k):
            o = _u32(d, o + 48)
    return o


def _shift(d, delta, extra_slots):
    """d with delta bytes more after its slot list (which takes
    extra_slots, slot and offset pairs, before its end): every offset moves"""
    slots = _slots(d)
    head = (len(slots) + 1) * 8
    body = bytearray(d[head:])
    out = bytearray()
    seen = set()

    def fix(at_in_d):
        """add delta to the pointer at d's offset at_in_d, in body"""
        b = at_in_d - head
        value = struct.unpack_from('<I', body, b)[0]
        if value:
            struct.pack_into('<I', body, b, value + delta)

    def obj(o):
        while o and o not in seen:
            seen.add(o)
            m = _u32(d, o + 4)
            if m and ('m', m) not in seen:
                seen.add(('m', m))
                fix(m)
                fix(m + 4)
            fix(o + 4)
            child, sibling = _u32(d, o + 44), _u32(d, o + 48)
            fix(o + 44)
            fix(o + 48)
            if child:
                obj(child)
            o = sibling
    for _slot, o in slots:
        if o:
            obj(o)
    for slot, o in slots + extra_slots:
        out += struct.pack('<iI', slot, o + delta if o and (slot, o) in slots else o)
    out += struct.pack('<iI', -1, 0)
    assert len(out) == head + delta
    return bytes(out + body)


def graft(dst, src, src_slot, inner_slots, own_slots, texture_map):
    """dst (a converted file) with src's slot src_slot tree appended under
    the same slot, inner_slots (slots of nodes inside that tree in src)
    listed at their copies, own_slots ((slot, path in slot 248's tree))
    listed at dst's own nodes, and the copied polygons' texture ids turned
    by texture_map"""
    s_slots = dict(_slots(src))
    root = s_slots[src_slot]
    pieces = {}  # start: (end, kind) in src
    order = []

    def take(start, end, kind):
        if start not in pieces:
            pieces[start] = (end, kind)
            order.append(start)

    def one(o):
        take(o, o + OBJECT_WORDS * 4, 'o')
        m = _u32(src, o + 4)
        if m:
            take(m, m + MODEL_WORDS * 4, 'm')
            v, p = _u32(src, m), _u32(src, m + 4)
            if v:
                take(v, _chunk_end(src, v, False), 'v')
            if p:
                take(p, _chunk_end(src, p, True), 'p')
        c = _u32(src, o + 44)
        if c:
            walk(c)

    def walk(o):
        while o:
            one(o)
            o = _u32(src, o + 48)
    one(root)
    d_slots = dict(_slots(dst))
    delta = (1 + len(inner_slots) + len(own_slots)) * 8
    base = len(dst) + delta
    base += -base % 4
    where, at = {}, base
    for start in order:
        where[start] = at
        at += pieces[start][0] - start
        at += -at % 4
    new = [(src_slot, where[root])]
    new += [(slot, where[s_slots[slot]]) for slot in inner_slots]
    body_root = d_slots[248]
    new += [(slot, _follow(dst, body_root, path) + delta) for slot, path in own_slots]
    out = bytearray(_shift(dst, delta, new))
    for start in order:
        out += bytes(where[start] - len(out))
        out += src[start:pieces[start][0]]

    def rebase(a):
        value = struct.unpack_from('<I', out, a)[0]
        if value:
            struct.pack_into('<I', out, a, where[value])
    for start in order:
        end, kind = pieces[start]
        o = where[start]
        if kind == 'o':
            for field in (4, 44, 48):
                rebase(o + field)
        elif kind == 'm':
            rebase(o)
            rebase(o + 4)
        elif kind == 'p':
            a = o
            while True:
                k = struct.unpack_from('<H', out, a)[0] & 0xff
                a += 2
                if k == 0xff:
                    break
                if k == 0 or 1 <= k <= 7:
                    continue
                if k in (8, 9):
                    tiny = struct.unpack_from('<H', out, a)[0]
                    tid = tiny & 0x1fff
                    struct.pack_into('<H', out, a, (tiny & ~0x1fff) | texture_map.get(tid, tid))
                    a += 2
                    continue
                a += 2 + struct.unpack_from('<H', out, a)[0] * 2
    # the slot's tree is its own: no sibling past its root
    struct.pack_into('<I', out, where[root] + 48, 0)
    return bytes(out)
