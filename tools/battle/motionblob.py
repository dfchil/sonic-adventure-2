"""Battle's own Chao motions (ULTIMATE.md, Chao motions) as a relocatable
blob (engine/dc/ultimate/land_blob.h). Battle's motion table (ChaoMain
lbl_59_data_2EB360, 622 entries of 28 bytes) matches the Dreamcast's 583
entry for entry and adds 39; its motions live in ChaoMotionsD.
    python3 -I tools/battle/motionblob.py MODULE OUT SECTION OFFSET...
MODULE is ChaoMotionsD; each OFFSET (hex) a motion in SECTION. The blob's
root is Uint32 count, then count NJS_MOTION pointers, each motion copied as
objblob.py copies one for a Chao's 40 nodes.
"""
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from gvm import load_prs  # noqa: E402
import gjmodel  # noqa: E402
import landblob  # noqa: E402
import objblob  # noqa: E402
import rel  # noqa: E402

CHAO_NODES = 40


def main(argv):
    module, out, section = argv[1], Path(argv[2]), int(argv[3])
    image, starts = rel.link(load_prs(module))
    img = gjmodel.Image(image, starts)
    blob = landblob.Blob()
    done = {}
    motions = []
    for offset in argv[4:]:
        at = starts[section] + int(offset, 16)
        if at not in done:
            done[at] = objblob.put_motion(blob, img, at, CHAO_NODES)
        motions.append(done[at])
    blob.align(4)
    root = blob.here()
    blob.put('I', len(motions))
    for motion_at in motions:
        blob.pointer(motion_at)
    data = blob.bytes(root)
    raw = out.with_suffix('.ulb')
    raw.write_bytes(data)
    subprocess.run([str(landblob.PRSKIT), 'compress', str(raw), str(out)], check=True)
    raw.unlink()
    print(f'{out.name}: {len(motions)} motions, {len(data)} bytes')


if __name__ == '__main__':
    main(sys.argv)
