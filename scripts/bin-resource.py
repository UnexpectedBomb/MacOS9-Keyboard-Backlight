#!/usr/bin/env python3
"""bin-resource.py FILE.bin TYPE ID OUT -- write one resource's data, taken out of a MacBinary file, to OUT.
bin-resource.py FILE.bin --data OUT    -- write its data fork instead.

TYPE is the four-character type, its trailing space included ('PPC '). build-kbdlight.sh --pack and build-cpuspeed.sh
--pack take the code of a tested build with it. It stops with a message, and writes nothing, if FILE is not a
MacBinary file or has no such resource or no data fork.
"""
import struct
import sys


def main():
    args = sys.argv[1:]
    data_fork = len(args) == 3 and args[1] == '--data'
    if not data_fork and (len(args) != 4 or len(args[1]) != 4):
        sys.exit(__doc__)
    path, out = args[0], args[-1]
    with open(path, 'rb') as f:
        b = f.read()
    if len(b) < 128 or b[0] != 0 or not 1 <= b[1] <= 63 or b[74] != 0 or b[82] != 0:
        sys.exit('bin-resource: %s is not a MacBinary file' % path)
    dlen, rlen = struct.unpack('>II', b[83:91])
    if data_fork:
        if not dlen or len(b) < 128 + dlen:
            sys.exit('bin-resource: %s has no whole data fork' % path)
        with open(out, 'wb') as f:
            f.write(b[128:128 + dlen])
        return
    kind, want = args[1], int(args[2])
    at = 128 + (dlen + 127) // 128 * 128
    fork = b[at:at + rlen]
    if rlen < 256 or len(fork) != rlen:
        sys.exit('bin-resource: %s has no whole resource fork' % path)
    data, mapo, _, maplen = struct.unpack('>4I', fork[:16])
    m = fork[mapo:mapo + maplen]
    types = struct.unpack('>H', m[24:26])[0]
    for i in range(struct.unpack('>h', m[types:types + 2])[0] + 1):
        t, last, refs = struct.unpack('>4sHH', m[types + 2 + 8 * i:types + 10 + 8 * i])
        if t != kind.encode('mac_roman'):
            continue
        for j in range(last + 1):
            e = m[types + refs + 12 * j:types + refs + 12 * j + 12]
            if struct.unpack('>h', e[:2])[0] != want:
                continue
            p = data + int.from_bytes(e[5:8], 'big')
            n = struct.unpack('>I', fork[p:p + 4])[0]
            body = fork[p + 4:p + 4 + n]
            if len(body) != n:
                sys.exit("bin-resource: '%s' %d is cut off in %s" % (kind, want, path))
            with open(out, 'wb') as f:
                f.write(body)
            return
    sys.exit("bin-resource: %s has no '%s' %d" % (path, kind, want))


main()
