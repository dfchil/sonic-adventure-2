"""Follow Dreamcast pictures from game steps to display selection.

    python3 tools/pictures.py --locate build/dc/images/1st_read.elf
    python3 tools/pictures.py end.bin
    python3 tools/pictures.py --since start.bin end.bin

The two histories in port_pictures retain the last few pictures. The
counters span the whole recording. Two snapshots from the same run
give the counts for just the route between them.
"""

import argparse
import struct
from collections import namedtuple

from config import content, fail
from sh_elf import ET_EXEC, ElfTables

# engine/dc's recorder. The foreground and the interrupt handler each
# publish their own sequence. The two timers read the same free-running clock.
HEADER = struct.Struct('<39I')
RECORD = struct.Struct('<5I')
MAIN, IRQ = 32, 64
SIZE = HEADER.size + (MAIN + IRQ) * RECORD.size
MAGIC = 0x32504153
MASK = 0xffffffff
MARKS = ('', 'step', 'request', 'flip', 'result', 'blank', 'lists', 'start', 'finish', 'select', 'hold')
RESULTS = ('not offered', 'split', 'fast off', 'render off', 'step count', 'retry', 'late', 'first CPU',
           'second CPU', 'PVR', 'warming up', 'engaged next frame')
HOLDS = ('field', 'countdown', 'slots held', 'texture', 'TA', 'render', 'TA and render', 'no ready slot', 'writing')
SELECTIONS = ('complete', 'overflow', 'recovered')
Event = namedtuple('Event', 'tick name serial slot detail')
Totals = namedtuple('Totals', 'steps requests frames splits late blanks selected overflow recovered '
                    'holds peak results flips lists starts finishes')


def locate(path):
    image = ElfTables(path, content(path), expected_type=ET_EXEC)
    for name, address, size, _, section in image.symbols():
        if name == '_port_pictures' and 0 < section < len(image.sections):
            if size != SIZE:
                fail(f'{path}: port_pictures has {size} bytes, expected {SIZE}')
            return f'dump binary memory pictures.bin {address:#x} {address + size:#x}'
    fail(f'{path}: no port_pictures, run make dc-pictures')


def records(data, offset, capacity, count):
    """A debugger may have stopped a writer between invalidating a slot and publishing its new contents."""
    marks = range(1, 5) if capacity == MAIN else range(5, 11)
    for index in range(max(0, count - capacity), count):
        position = offset + index % capacity * RECORD.size
        sequence, tick, mark, serial, detail = RECORD.unpack_from(data, position)
        if sequence != index + 1:
            if index == count - capacity and sequence in (count, count + 1):
                continue
            fail(f'offset {position}: expected sequence {index + 1}, got {sequence}')
        kind, slot = mark & 255, mark >> 8
        if kind not in marks or slot > 3:
            fail(f'offset {position}: invalid mark {mark:#x}')
        yield Event(tick, MARKS[kind], serial, slot, detail)


def elapsed(tick, origin):
    """Signed separation of retained events, less than half a timer period apart."""
    return ((tick - origin + (1 << 31)) & MASK) - (1 << 31)


def decode(data):
    if len(data) != SIZE:
        fail(f'expected {SIZE} bytes from port_pictures, got {len(data)}')
    control, main, irq, tag, *words = HEADER.unpack_from(data)
    if tag != MAGIC or control > 4:
        fail('unrecognized port_pictures header, check the link and let the recorder start')
    totals = Totals(*words[:9], tuple(words[9:18]), words[18], tuple(words[19:31]), *words[31:])
    foreground = list(records(data, HEADER.size, MAIN, main))
    interrupts = list(records(data, HEADER.size + MAIN * RECORD.size, IRQ, irq))
    events = foreground + interrupts
    if events:
        anchor = events[0].tick
        events.sort(key=lambda event: elapsed(event.tick, anchor))
    return control, totals, events


def complete(data, t):
    """Each writer updates its totals before publishing the record count."""
    _, main, irq, *_ = HEADER.unpack_from(data)
    return (main == t.steps + t.requests + t.frames + t.flips
            and irq == t.blanks + sum(t.holds) + t.selected + t.overflow + t.recovered + t.lists + t.starts + t.finishes
            and t.frames == sum(t.results) and t.splits == t.results[1] and t.late <= t.frames
            and t.blanks == sum(t.holds) + t.selected + t.overflow + t.recovered)


def difference(end, start):
    """Counts are cumulative. The longest run since boot cannot be subtracted."""
    def subtract(a, b):
        if a < b:
            fail('counter went backwards, use snapshots in order from one recording')
        return a - b

    return Totals(*(subtract(a, b) for a, b in zip(end[:9], start[:9])),
                  tuple(map(subtract, end.holds, start.holds)), None,
                  tuple(map(subtract, end.results, start.results)),
                  *(subtract(a, b) for a, b in zip(end[12:], start[12:])))


def quantity(n, name, plural=None):
    return f'{n} {name if n == 1 else plural or name + "s"}'


def summary(t):
    yield ', '.join(quantity(n, name) for n, name in (
        (t.steps, 'step'), (t.frames, 'frame'), (t.splits, 'split'), (t.late, 'late frame'), (t.requests, 'request')))
    if t.frames:
        yield 'frame decisions   ' + '   '.join(f'{name} {n}' for name, n in zip(RESULTS, t.results) if n)
    yield (f'flips {t.flips}   final lists {t.lists}   render starts {t.starts}   finishes {t.finishes}')
    # Field and interval gates precede the display decision. A repeated
    # address during either gate cannot tell us a render missed its deadline.
    field, countdown, *held = t.holds
    checks = t.blanks - field - countdown
    yield ', '.join((quantity(t.blanks, 'blank'), quantity(field, 'field skip'), quantity(countdown, 'countdown skip')))
    yield ', '.join((quantity(t.selected, 'selection') + ' from ' + quantity(checks, 'display check'),
                     quantity(t.overflow, 'overflow'), quantity(t.recovered, 'recovery', 'recoveries'),
                     quantity(sum(held), 'hold')))
    if sum(held):
        yield 'holds   ' + '   '.join(f'{name} {n}' for name, n in zip(HOLDS[2:], held) if n)
    if t.peak is not None:
        yield f'longest hold run {t.peak}'


def history(events):
    """Join requests by picture number. A slot alone is reused every few blanks."""
    requested = {e.serial: e for e in events if e.name == 'request'}
    for tick, name, serial, slot, detail in events:
        if name == 'step':
            text = f'presentation step {serial}  step {detail & 255} of {detail >> 8}'
        elif name == 'result':
            reason = detail & 255
            if reason >= len(RESULTS):
                fail(f'invalid frame result {reason}')
            text = f'{RESULTS[reason]}  late {detail >> 8}'
        elif name == 'blank':
            text = f'previous {serial}  pending {detail:#x}'
            if detail & 4:
                text += '  render end pending'
        elif name == 'hold':
            reason = detail & 255
            if reason >= len(HOLDS):
                fail(f'invalid hold reason {reason}')
            text = f'previous {serial}  {HOLDS[reason]}'
            if detail & 0x100:
                text += '  also writing'
        else:
            text = f'picture {serial}  slot {slot}'
            if name == 'request':
                text += f'  presentation step {detail}'
            elif name == 'flip':
                text += '  first of pair' if detail else '  final'
            elif name == 'lists':
                text += f'  mask {detail:#x}'
            elif name == 'start':
                text += f'  field {detail}'
            elif name == 'finish':
                text += f'  render {detail}'
            elif name == 'select':
                if detail >= len(SELECTIONS):
                    fail(f'invalid selection {detail}')
                text += f'  {SELECTIONS[detail]}'
                request = requested.get(serial)
                if request is not None and elapsed(tick, request.tick) >= 0:
                    text += f'  presentation step {request.detail}  age {elapsed(tick, request.tick)}'
        yield f'{elapsed(tick, events[0].tick):8}   {name:9} {text}'


def report(data, since=None):
    control, totals, events = decode(data)
    if since is not None:
        _, start, _ = decode(since)
        if not complete(since, start) or not complete(data, totals):
            fail('incomplete counters, freeze both snapshots between updates')
        yield from summary(difference(totals, start))
        return
    yield f'control {control}   retained events in timer counts'
    yield from history(events)
    if complete(data, totals):
        yield from summary(totals)
    else:
        yield 'incomplete counters, freeze the recorder between updates for route totals'


def main():
    parser = argparse.ArgumentParser(prog='pictures', description=__doc__.splitlines()[0])
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--locate', action='store_true', help='print the dump command for the linked ELF')
    mode.add_argument('--since', metavar='START', help='report just the counts since this earlier dump')
    parser.add_argument('path', metavar='FILE', help='port_pictures dump, or 1st_read.elf with --locate')
    args = parser.parse_args()
    if args.locate:
        try:
            print(locate(args.path))
        except ValueError as error:
            fail(error)
    else:
        print(*report(content(args.path), content(args.since) if args.since else None), sep='\n')


if __name__ == '__main__':
    main()
