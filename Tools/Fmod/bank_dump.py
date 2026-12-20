#!/usr/bin/env python3
"""FMOD Studio bank inspector and differ (development tool, no dependencies).

  bank_dump.py tree  <bank> [--depth N] [--collapse] [--hex N]
  bank_dump.py fsb   <bank>
  bank_dump.py diff  <bankA> <bankB> [--max N]
  bank_dump.py chunk <bank> <path> [--hex N]        path like PROJ/EVTS/EVNT[0]/EVTB

A bank is a RIFF 'FEV ' file.  Every chunk is `id[4] size[4] data[size]` padded to an even
size (the pad byte is not counted in `size`); LIST chunks hold a 4 byte list type and children.
"""
import struct
import sys

LIST_IDS = (b'LIST', b'RIFF')

FSB_FREQ = {1: 8000, 2: 11000, 3: 11025, 4: 16000, 5: 22050, 6: 24000, 7: 32000, 8: 44100, 9: 48000}
FSB_MODE = {0: 'none', 1: 'pcm8', 2: 'pcm16', 3: 'pcm24', 4: 'pcm32', 5: 'pcmfloat', 6: 'gcadpcm', 7: 'imaadpcm',
            8: 'vag', 9: 'hevag', 10: 'xma', 11: 'mpeg', 12: 'celt', 13: 'at9', 14: 'xwma', 15: 'vorbis', 16: 'fadpcm'}


class Node:
    __slots__ = ('id', 'list_type', 'off', 'size', 'children', 'parent', 'data_off', 'data_end')

    def __init__(self, cid, list_type, off, size, parent):
        self.id = cid
        self.list_type = list_type
        self.off = off                # offset of the 8 byte chunk header
        self.size = size              # declared size (unpadded)
        self.children = []
        self.parent = parent
        self.data_off = off + 8 + (4 if list_type is not None else 0)
        self.data_end = off + 8 + size

    @property
    def name(self):
        n = self.id.decode('latin1')
        if self.list_type is not None:
            n = 'LIST:' + self.list_type.decode('latin1')
        return n

    def path(self):
        parts = []
        node = self
        while node.parent is not None:
            sibs = [s for s in node.parent.children if s.name == node.name]
            idx = sibs.index(node)
            parts.append(node.name if len(sibs) == 1 else '%s[%d]' % (node.name, idx))
            node = node.parent
        return '/'.join(reversed(parts))


def parse(data):
    """Parse a RIFF bank into a Node tree rooted at the RIFF chunk."""
    if data[:4] != b'RIFF' or data[8:12] != b'FEV ':
        raise ValueError('not an FMOD bank (RIFF/FEV expected)')
    size = struct.unpack_from('<I', data, 4)[0]
    root = Node(b'RIFF', b'FEV ', 0, size, None)
    if root.data_end != len(data):
        raise ValueError('RIFF size %d does not match file size %d' % (root.data_end, len(data)))

    def walk(parent):
        o = parent.data_off
        end = parent.data_end
        while o < end:
            cid = data[o:o + 4]
            sz = struct.unpack_from('<I', data, o + 4)[0]
            if cid == b'LIST':
                node = Node(cid, data[o + 8:o + 12], o, sz, parent)
                parent.children.append(node)
                walk(node)
            else:
                node = Node(cid, None, o, sz, parent)
                parent.children.append(node)
            o += 8 + sz + (sz & 1)
        if o != end and o != end + 1:
            raise ValueError('chunk overrun in %s' % parent.name)

    walk(root)
    return root


def body(data, node):
    return data[node.data_off:node.data_end]


def find(root, path):
    node = root
    for part in path.split('/'):
        idx = 0
        if part.endswith(']'):
            part, idx = part[:-1].split('[')
            idx = int(idx)
        want = part
        sibs = [c for c in node.children if c.name.rstrip() == want.rstrip() or c.id.decode('latin1').rstrip() == want.rstrip()
                or (c.list_type is not None and c.list_type.decode('latin1') == want)]
        node = sibs[idx]
    return node


def guid_str(b):
    a, b2, c = struct.unpack_from('<IHH', b, 0)
    return '{%08x-%04x-%04x-%s-%s}' % (a, b2, c, b[8:10].hex(), b[10:16].hex())


def parse_fsb(blob):
    """Parse an FSB5 header. Returns dict or None."""
    if blob[:4] != b'FSB5':
        return None
    version, num, shdr, nname, dsize, mode = struct.unpack_from('<6I', blob, 4)
    hdr_len = 60 if version == 1 else 64
    info = dict(version=version, numSamples=num, sampleHeaderSize=shdr, nameTableSize=nname, dataSize=dsize,
                mode=mode, modeName=FSB_MODE.get(mode, '?'), headerLen=hdr_len,
                zero=blob[28:36].hex(), hash=blob[36:52].hex(), dummy=blob[52:60].hex(), samples=[])
    o = hdr_len
    for i in range(num):
        m = struct.unpack_from('<Q', blob, o)[0]
        s = dict(raw=m, extra=m & 1, freqIdx=(m >> 1) & 15, chbits=(m >> 5) & 3,
                 dataOffset=((m >> 7) & 0x3FFFFFF) << 4, samples=(m >> 33) & 0x3FFFFFFF, chunks=[])
        o += 8
        more = s['extra']
        while more:
            v = struct.unpack_from('<I', blob, o)[0]
            more = v & 1
            csz = (v >> 1) & 0xFFFFFF
            ctype = v >> 25
            s['chunks'].append((ctype, csz, blob[o + 4:o + 4 + csz].hex()))
            o += 4 + csz
        info['samples'].append(s)
    info['namesOffset'] = hdr_len + shdr
    info['dataOffset'] = hdr_len + shdr + nname
    if nname:
        base = hdr_len + shdr
        offs = struct.unpack_from('<%dI' % num, blob, base)
        names = []
        for oo in offs:
            e = blob.index(b'\0', base + oo)
            names.append(blob[base + oo:e].decode('latin1'))
        info['names'] = names
    return info


def fsb_of(data):
    root = parse(data)
    snd = [c for c in root.children if c.id == b'SND ']
    if not snd:
        return None, None
    blob = body(data, snd[0])
    # the SND chunk has leading zero padding before the FSB5 magic
    k = blob.find(b'FSB5')
    return k, parse_fsb(blob[k:])


def tree(data, depth=99, collapse=False, hexn=0):
    root = parse(data)
    out = []

    def show(node, level):
        pad = '  ' * level
        extra = ''
        if node.list_type is None and hexn:
            extra = ' ' + data[node.data_off:node.data_off + hexn].hex()
        out.append('%s%s%s  @%d size=%d%s' % (pad, node.id.decode('latin1'),
                                             (':' + node.list_type.decode('latin1')) if node.list_type else '',
                                             node.off, node.size, extra))
        if level >= depth:
            return
        i = 0
        kids = node.children
        while i < len(kids):
            k = kids[i]
            if collapse:
                j = i
                while j < len(kids) and kids[j].name == k.name and kids[j].size == k.size:
                    j += 1
                if j - i > 2:
                    show(k, level + 1)
                    out.append('%s  ... x%d identical-size siblings of %s' % (pad, j - i - 1, k.name))
                    i = j
                    continue
            show(k, level + 1)
            i += 1

    show(root, 0)
    return '\n'.join(out)


def runs(a, b):
    """Differing byte ranges (start, end) between two equal-length byte strings."""
    res = []
    i = 0
    n = len(a)
    while i < n:
        if a[i] != b[i]:
            j = i
            gap = 0
            while j < n:
                if a[j] != b[j]:
                    gap = 0
                else:
                    gap += 1
                    if gap > 3:
                        break
                j += 1
            end = j - gap + 1 if gap else j
            res.append((i, end))
            i = j
        else:
            i += 1
    return res


def diff_banks(da, db, max_runs=40):
    ra, rb = parse(da), parse(db)
    lines = []

    def cmp(na, nb):
        pa = na.path() or '<root>'
        if na.size != nb.size:
            lines.append('%-40s SIZE %d -> %d' % (pa, na.size, nb.size))
        if na.list_type is None and nb.list_type is None:
            x, y = body(da, na), body(db, nb)
            if len(x) == len(y):
                rr = runs(x, y)
                if rr:
                    s = []
                    for (st, en) in rr[:max_runs]:
                        s.append('+0x%x..0x%x [%s -> %s]' % (st, en, x[st:en][:16].hex(), y[st:en][:16].hex()))
                    lines.append('%-40s DIFF %d run(s): %s' % (pa, len(rr), '; '.join(s)))
            elif len(x) != len(y):
                # common prefix / suffix to localize
                p = 0
                while p < min(len(x), len(y)) and x[p] == y[p]:
                    p += 1
                s = 0
                while s < min(len(x), len(y)) - p and x[-1 - s] == y[-1 - s]:
                    s += 1
                lines.append('%-40s   changed middle: common prefix %d, common suffix %d' % (pa, p, s))
            return
        # list: compare list type, then children by order (paired by id when counts match)
        ka, kb = na.children, nb.children
        if [k.name for k in ka] != [k.name for k in kb]:
            lines.append('%-40s CHILD LAYOUT %s -> %s' % (pa, [k.name for k in ka][:12], [k.name for k in kb][:12]))
        for i in range(min(len(ka), len(kb))):
            if ka[i].name == kb[i].name:
                cmp(ka[i], kb[i])

    cmp(ra, rb)
    return lines


def main(argv):
    if len(argv) < 3:
        print(__doc__)
        return 2
    cmd = argv[1]

    def opt(name, default):
        if name in argv:
            return argv[argv.index(name) + 1]
        return default

    if cmd == 'tree':
        data = open(argv[2], 'rb').read()
        print(tree(data, int(opt('--depth', 99)), '--collapse' in argv, int(opt('--hex', 0))))
    elif cmd == 'fsb':
        data = open(argv[2], 'rb').read()
        k, info = fsb_of(data)
        if not info:
            print('no FSB5')
            return 1
        print('FSB5 at SND+%d' % k)
        for key, v in info.items():
            if key == 'samples':
                for i, s in enumerate(v):
                    print('  sample %d: %s' % (i, s))
            else:
                print('  %s: %s' % (key, v))
    elif cmd == 'diff':
        da = open(argv[2], 'rb').read()
        db = open(argv[3], 'rb').read()
        for ln in diff_banks(da, db, int(opt('--max', 40))):
            print(ln)
    elif cmd == 'chunk':
        data = open(argv[2], 'rb').read()
        node = find(parse(data), argv[3])
        b = body(data, node)
        n = int(opt('--hex', 256))
        print('%s @%d size=%d' % (node.path(), node.off, node.size))
        for i in range(0, min(len(b), n), 16):
            print('%6x  %s' % (i, b[i:i + 16].hex(' ')))
    else:
        print(__doc__)
        return 2
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
