#!/usr/bin/env python3
"""tools/bench/menubench.py RUN [RUN2]

What each key of an ATARI_MENU_BENCH=1 run took, in ms, from
RUN.<part>.d/drive/MENU.TXT (tmp/bench/NAME, as menubench.sh leaves them): until its sound, until the first change on screen was up, until
the last one was, the biggest update's time, and the bytes read and written
on the way. With RUN2, the two runs side by side, and the screens (Mnn.RAW)
that differ, by how many pixels.
"""
import os, sys

SMALL = 6  # tiles: a turning cursor, not an answer to a key

def load(d):
    ev = []
    with open(os.path.join(d, 'MENU.TXT'), encoding='latin-1') as f:
        for line in f:
            p = line.rstrip().split(' ', 3)
            ev.append((int(p[0]) * 5, p[1], int(p[2]), p[3] if len(p) > 3 else ''))
    return ev

def steps(ev):
    out, cur = [], None
    for t, k, a, s in ev:
        if k in 'BK':
            cur = dict(name=s or 'start', t=t, quit=None, sound=None, first=None, last=None,
                       big=0, read=0, wrote=0, n=0, small=None)
            out.append(cur)
            start = None
        if cur is None:
            continue
        dt = t - cur['t']
        if k == 'U':
            start = t
        elif k == 'F' and a > 0:
            if cur['small'] is None:
                cur['small'] = dt
            if a > SMALL or cur['first'] is None:
                if cur['first'] is None:
                    cur['first'] = dt
                cur['last'] = dt
                cur['n'] += 1
            if start is not None:
                cur['big'] = max(cur['big'], t - start)
        elif k == 'X':
            cur['quit'] = dt
        elif k == 'S' and cur['sound'] is None:
            cur['sound'] = dt
        elif k == 'L':
            cur['read'] += a
        elif k == 'W':
            cur['wrote'] += a
    return out

def num(v):
    return '-' if v is None else str(v)

def show(a):
    for s in a:
        print('%-24s %6s %6s %6s %6d %4d %8d %7d' % (s['name'], num(s['sound']), num(s['first']),
              num(s['last']), s['big'], s['n'], s['read'], s['wrote']) +
              (' out at %d' % s['quit'] if s['quit'] else ''))

def compare(a, b, dirs):
    for i, (s, t) in enumerate(zip(a, b)):
        diff = ''
        pa, pb = (os.path.join(d, 'M%02d.RAW' % i) for d in dirs)
        if os.path.exists(pa) and os.path.exists(pb):
            # screen i + 1 is what key i left
            pa, pb = (os.path.join(d, 'M%02d.RAW' % i) for d in dirs)
            x, y = open(pa, 'rb').read(), open(pb, 'rb').read()
            n = sum(p != q for p, q in zip(x[:64000], y[:64000]))
            diff = ('%d px' % n if n else '') + (' colours' if x[64000:] != y[64000:] else '')
        print('%-24s %6s ->%6s %6s ->%6s %6s ->%6s %8d ->%7d  %s' % (
            s['name'], num(s['sound']), num(t['sound']), num(s['first']), num(t['first']),
            num(s['last']), num(t['last']), s['read'], t['read'], diff))

def main():
    runs = sys.argv[1:3]
    if len(runs) == 1:
        print('%-24s %6s %6s %6s %6s %4s %8s %7s' % ('', 'sound', 'first', 'last', 'update', 'n', 'read', 'wrote'))
    else:
        print('%-24s %15s %15s %15s %17s' % ('', 'sound', 'first', 'last', 'read'))
    for part in '1234':
        dirs = ['%s.%s.d/drive' % (r, part) for r in runs]
        if not all(os.path.exists(os.path.join(d, 'MENU.TXT')) for d in dirs):
            continue
        if len(runs) == 1:
            show(steps(load(dirs[0])))
        else:
            compare(steps(load(dirs[0])), steps(load(dirs[1])), dirs)

main()
