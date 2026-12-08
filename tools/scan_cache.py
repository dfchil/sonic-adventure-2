"""A store of what a scan of the tree's sources found, by the files each
finding read, for the scans make runs as it reads its makefiles.

A finding holds while each file it read has the size and the digest it had
then. A file whose size and modification time are as they were is taken to
be as it was, without its digest, but for a time taken within RACY_NS of the
file's last change, which a file system's coarse clock could keep across a
second change of the same size: then the digest decides, as git's index
does for a racily clean file.

The whole store holds while each directory of the tree, but build/, .git/,
orig/ and Python's caches, holds the names it held, and each of tools/'s
Python files has the digest it had. So a file made, removed or renamed in
the tree, which a search for an include could find, drops the store, as
does a change to the scanning code, but a file git or an editor writes
again in place of itself, which changes its directory's modification time,
doesn't. A store that can't be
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
VERSION = 2
SKIPPED = {'build', '.git', 'orig'}
CACHES = '__pycache__'
RACY_NS = 2_000_000_000
# None records a missing file. CHANGED invalidates the cached result.
CHANGED = object()


def digest(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def settled(mtime_ns):
    """mtime_ns, a modification time, where it is old enough to tell a
    change by, or None."""
    return mtime_ns if time.time_ns() - mtime_ns >= RACY_NS else None


def look(path):
    """Read the digest before the mtime so a save during hashing is visible in the timestamp."""
    try:
        found = digest(path)
        status = os.stat(path)
    except OSError:
        return None
    return [status.st_size, status.st_mtime_ns, found]


def stamp(seen):
    """The size, the settled modification time and the digest of the file
    seen, as look() gives it, or None for no file."""
    return seen and [seen[0], settled(seen[1]), seen[2]]


def tree():
    """The digest of the names in each directory of the tree but the skipped
    ones, and the digest of each of tools/'s Python files, by path."""
    # New headers outside the walked directories can change include resolution.
    found = {}
    for top, directories, files in os.walk('.'):
        names = '\0'.join(sorted(name for name in directories + files if name != CACHES))
        directories[:] = [name for name in directories
                          if name != CACHES and (top != '.' or name not in SKIPPED)]
        found[top] = hashlib.sha256(names.encode(errors='surrogateescape')).hexdigest()
    for path in sorted(Path('tools').glob('*.py')):
        found[str(path)] = digest(path)
    return found


class Store:
    """The findings of one scan, by key, in the file at path."""

    def __init__(self, path):
        self.path = Path(path)
        self.began = time.time_ns()
        self.findings = {}
        self.kept = {}
        # whether each file is as a stamp says, by its path and the stamp, so
        # that a run reads each file once however many findings read it
        self.checked = {}
        # Recent files need a second check after scanning.
        self.before = {}
        try:
            self.shape = tree()
        except OSError:
            self.shape = None
            return
        try:
            held = json.loads(self.path.read_bytes())
        except (OSError, ValueError):
            return
        if isinstance(held, dict) and held.get('version') == VERSION and held.get('tree') == self.shape:
            findings = held.get('findings')
            if isinstance(findings, dict):
                self.findings = findings

    def recent(self, mtime_ns):
        """Could a write during this run have the same timestamp?"""
        return mtime_ns > self.began - RACY_NS

    def get(self, key):
        """The finding for key, if each file it read is as it was."""
        held = self.findings.get(key)
        if held is None:
            return None
        try:
            value = held['value']
            # Even on a miss, put() needs the pre-scan stamps for recent files.
            read = [[path, self.same(path, then)] for path, then in held['read']]
        except (LookupError, TypeError, ValueError):
            return None
        if any(now is CHANGED for _, now in read):
            return None
        self.kept[key] = {'value': value, 'read': read}
        return value

    def same(self, path, then):
        """Return the current stamp if the file still matches, or CHANGED."""
        if not isinstance(path, str):
            raise TypeError(path)
        checked = (path, None if then is None else tuple(then))
        if checked not in self.checked:
            self.checked[checked] = self.compare(path, then)
        return self.checked[checked]

    def compare(self, path, then):
        try:
            status = os.stat(path)
            if then is None:
                return CHANGED
            size, mtime, held = then
            if self.recent(status.st_mtime_ns):
                if path not in self.before:
                    self.before[path] = look(path)
                seen = self.before[path]
                return stamp(seen) if seen and seen[0] == size and seen[2] == held else CHANGED
            if status.st_size != size:
                return CHANGED
            if status.st_mtime_ns == mtime:
                return then
            return [size, status.st_mtime_ns, held] if digest(path) == held else CHANGED
        except OSError:
            return None if then is None else CHANGED

    def put(self, key, value, read):
        """Hold value, a JSON value, for key, found by reading the files at the
        paths read."""
        found = []
        for path in sorted(set(map(str, read))):
            seen = look(path)
            # A recent file needs matching stamps before and after the scan.
            if seen and self.recent(seen[1]) and seen != self.before.get(path):
                return
            found.append([path, stamp(seen)])
        self.kept[key] = {'value': value, 'read': found}

    def write(self):
        """Keep the findings got or put since the store was read."""
        if self.shape is None or not self.path.parent.is_dir():
            return
        data = json.dumps({'version': VERSION, 'tree': self.shape, 'findings': self.kept}, sort_keys=True).encode()
        try:
            if not self.path.is_file() or self.path.read_bytes() != data:
                save(self.path, data)
        except (OSError, SystemExit):
            pass
