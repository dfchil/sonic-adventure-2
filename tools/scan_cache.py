"""A store of what a scan of the tree's sources found, by the files each
finding read, for the scans make runs as it reads its makefiles.

A finding holds while each file it read has the size and the digest it had
then. A file whose size and modification time are as they were is taken to
be as it was, without its digest, but for a time taken within RACY_NS of the
file's last change, which a file system's coarse clock could keep across a
second change of the same size: then the digest decides, as git's index
does for a racily clean file.

The whole store holds while each directory of the tree, but build/, .git/,
orig/ and Python's caches, has the modification time it had, and each of
tools/'s Python files the digest it had. So a file made, removed or renamed
in the tree, which a search for an include could find, drops the store, as
does a change to the scanning code. A directory's time taken within RACY_NS
of its change is no time the next run can match. A store that can't be
read is empty, and one that can't be written is lost, so either costs a
full scan and no more. A store goes only into a directory there already, so
that a scan writes nothing under build/ that make itself didn't make, as a
make that refuses its goals must not."""
import hashlib
import json
import os
from pathlib import Path
import time

from config import save

# the stores' shape, so that a store of another reads as empty
VERSION = 1
SKIPPED = {'build', '.git', 'orig'}
CACHES = '__pycache__'
RACY_NS = 2_000_000_000


def digest(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def settled(mtime_ns):
    """mtime_ns, a modification time, where it is old enough to tell a
    change by, or None."""
    return mtime_ns if time.time_ns() - mtime_ns >= RACY_NS else None


def stamp(path):
    """The size, the settled modification time and the digest of the file at
    path, or None for no file."""
    try:
        status = os.stat(path)
        return [status.st_size, settled(status.st_mtime_ns), digest(path)]
    except OSError:
        return None


def same(path, then):
    """Whether the file at path is as then, the stamp it had, says."""
    try:
        status = os.stat(path)
        return then is not None and status.st_size == then[0] and (
            status.st_mtime_ns == then[1] or digest(path) == then[2])
    except OSError:
        return then is None


def tree():
    """The modification time of each directory of the tree but the skipped
    ones, or a mark no other run gives for one too new to tell a change by,
    and the digest of each of tools/'s Python files, by path."""
    found = {}
    for top, directories, _ in os.walk('.'):
        directories[:] = [name for name in directories
                          if name != CACHES and (top != '.' or name not in SKIPPED)]
        found[top] = settled(os.stat(top).st_mtime_ns) or f'racy {os.getpid()} {time.time_ns()}'
    for path in sorted(Path('tools').glob('*.py')):
        found[str(path)] = digest(path)
    return found


class Store:
    """The findings of one scan, by key, in the file at path."""

    def __init__(self, path):
        self.path = Path(path)
        self.shape = tree()
        self.findings = {}
        self.kept = {}
        # whether each file is as a stamp says, by its path and the stamp, so
        # that a run reads each file once however many findings read it
        self.checked = {}
        try:
            held = json.loads(self.path.read_bytes())
        except (OSError, ValueError):
            return
        if isinstance(held, dict) and held.get('version') == VERSION and held.get('tree') == self.shape:
            self.findings = held.get('findings', {})

    def get(self, key):
        """The finding for key, if each file it read is as it was."""
        held = self.findings.get(key)
        if held is None or not all(self.same(path, then) for path, then in held['read']):
            return None
        self.kept[key] = held
        return held['value']

    def same(self, path, then):
        checked = (path, None if then is None else tuple(then))
        if checked not in self.checked:
            self.checked[checked] = same(path, then)
        return self.checked[checked]

    def put(self, key, value, read):
        """Hold value, a JSON value, for key, found by reading the files at the
        paths read."""
        self.kept[key] = {'value': value, 'read': [[path, stamp(path)] for path in sorted(set(map(str, read)))]}

    def write(self):
        """Keep the findings got or put since the store was read."""
        if not self.path.parent.is_dir():
            return
        data = json.dumps({'version': VERSION, 'tree': self.shape, 'findings': self.kept}, sort_keys=True).encode()
        try:
            if not self.path.is_file() or self.path.read_bytes() != data:
                save(self.path, data)
        except (OSError, SystemExit):
            pass
