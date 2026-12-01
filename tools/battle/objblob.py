"""Battle objects (chunk model trees and their motions) as a relocatable
blob, as tools/battle/landblob.py makes lands (ULTIMATE.md, step 4): the
Kindergarten's new doors, and the rooms' characters after them.

    python3 -I tools/battle/objblob.py MODULE OUT OBJECT[:MOTION] ...

each OBJECT and MOTION is SECTION:OFFSET in MODULE's linked image (MOTION
may be '-'). The blob's root (engine/dc/ultimate/land_blob.h) is:
    Uint32 count; then count pairs of NJS_CNK_OBJECT *, NJS_MOTION *
in the order given. A motion's keys copy as 32-bit words: positions,
angles, scales and vectors (a frame and three values each); a factor this
tool can't size stops it.
"""
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import gjmodel  # noqa: E402
import landblob  # noqa: E402
import rel  # noqa: E402
from gvm import load_prs  # noqa: E402

# a factor's bit in NJS_MOTION.type, and its key's words
KEY_WORDS = {0: 4, 1: 4, 2: 4, 3: 4}  # POS, ANG, SCL, VEC


def count_nodes(img, address):
    n = 1
    if img.u32(address + 44):
        n += count_nodes(img, img.u32(address + 44))
    if img.u32(address + 48):
        n += count_nodes(img, img.u32(address + 48))
    return n


def put_motion(blob, img, motion, nodes):
    mdata, frames = img.u32(motion), img.u32(motion + 4)
    kind, inp_fn = img.u16(motion + 8), img.u16(motion + 10)
    factors = inp_fn & 0xf
    bits = [b for b in range(16) if kind & (1 << b)][:factors]
    for b in bits:
        if b not in KEY_WORDS:
            raise ValueError(f'motion {motion:#x}: factor bit {b} not handled')
    entries = []
    for node in range(nodes):
        entry = mdata + node * factors * 8
        keys = []
        for i, b in enumerate(bits):
            p, nb = img.u32(entry + i * 4), img.u32(entry + factors * 4 + i * 4)
            if not p or not nb:
                keys.append((None, 0))
                continue
            blob.align(4)
            at = blob.here()
            for k in range(nb * KEY_WORDS[b]):
                word = img.u32(p + k * 4)
                blob.put('I', word)
            keys.append((at, nb))
        entries.append(keys)
    blob.align(4)
    mdata_at = blob.here()
    for keys in entries:
        for at, _ in keys:
            blob.pointer(at)
        for _, nb in keys:
            blob.put('I', nb)
    motion_at = blob.here()
    blob.pointer(mdata_at)
    blob.put('IHH', frames, kind, inp_fn)
    return motion_at


def main(argv):
    module, out = argv[1], Path(argv[2])
    image, starts = rel.link(load_prs(module))
    img = gjmodel.Image(image, starts)

    def place(spec):
        section, offset = spec.split(':')
        return starts[int(section)] + int(offset, 16)

    blob = landblob.Blob()
    items = []
    for spec in argv[3:]:
        if spec.startswith('--tex-offset='):
            gjmodel.TEX_OFFSET = int(spec.split('=', 1)[1])
            continue
        if spec.startswith('--tex-map='):
            # ids as 18-19-20: each the next new id from 0
            gjmodel.TEX_MAP = {int(v): i for i, v in enumerate(spec.split('=', 1)[1].split('-'))}
            continue
        obj_spec, _, motion_spec = spec.partition(':')
        obj_spec = obj_spec + ':' + motion_spec.split(':')[0] if motion_spec.count(':') else obj_spec
        parts = spec.split(':')
        obj = place(':'.join(parts[:2]))
        motion = place(':'.join(parts[2:4])) if len(parts) >= 4 else None
        root = landblob.put_tree(blob, gjmodel.read_object(img, obj))
        motion_at = put_motion(blob, img, motion, count_nodes(img, obj)) if motion else None
        items.append((root, motion_at))
    blob.align(4)
    table = blob.here()
    blob.put('I', len(items))
    for root, motion_at in items:
        blob.pointer(root)
        blob.pointer(motion_at)
    data = blob.bytes(table)
    if out.suffix.lower() == '.prs':
        raw = out.with_suffix('.ulb')
        raw.write_bytes(data)
        subprocess.run([str(landblob.PRSKIT), 'compress', str(raw), str(out)], check=True)
        raw.unlink()
    else:
        out.write_bytes(data)
    print(f'{out.name}: {len(items)} objects, {len(data)} bytes')


if __name__ == '__main__':
    main(sys.argv)
