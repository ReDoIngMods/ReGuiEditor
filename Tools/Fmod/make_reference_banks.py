#!/usr/bin/env python3
"""Build the reference bank corpus used to reverse engineer the FMOD bank format (development only).

Every case changes exactly one thing against the baseline case and is built with FMOD Studio 2.02.05's
command line into C:/tmp/fmodref/<case>/project/Build/Banks/.  GUIDs are fixed, so diffs are deterministic.

  make_reference_banks.py [--only name,name] [--jobs N] [--list]
"""
import argparse
import concurrent.futures as cf
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import fmodproj as fp  # noqa: E402

OUT = 'C:/tmp/fmodref'


def ev(name='video', folders=('regui', 'template'), guid=None, **audio):
    return fp.EventDef(name=name, folders=list(folders), guid=guid, audio=fp.Audio(**audio))


def cases():
    out = []

    def add(name, **kw):
        out.append(fp.Case(name=name, **kw))

    add('base')
    # event name length
    for n in (1, 8, 32, 64):
        add('evname_%d' % n, events=[ev(name=('abcdefghij' * 7)[:n])])
    add('evname_other', events=[ev(name='zzzzvideo')])
    # event folder path depth and names
    add('folder_1', events=[ev(folders=['regui'])])
    add('folder_3', events=[ev(folders=['regui', 'template', 'deep'])])
    add('folder_other', events=[ev(folders=['mymod', 'clips'])])
    # bank name and guid
    for n in (1, 15, 40):
        add('bankname_%d' % n, bank_name=('qrstuvwxyz' * 5)[:n])
    add('bankguid', bank_guid=fp.det_guid('altbank'))
    add('eventguid', events=[ev(guid=fp.det_guid('alt-event'))])
    # audio length
    for s in (0.5, 5.0, 30.0):
        add('len_%s' % str(s).replace('.', 'p'), events=[ev(seconds=s)])
    # sample rate
    for r in (22050, 24000, 44100, 48000):
        add('rate_%d' % r, events=[ev(rate=r)])
    # channels
    add('ch_1', events=[ev(channels=1)])
    # encoding formats
    for e in range(1, 7):
        add('enc_%d' % e, encoding=e)
    # sample rate mode
    for m in (0, 2):
        add('ratemode_%d' % m, sample_rate_mode=m)
    # different signal
    add('signal_b', events=[ev(seed=5)])
    add('silent', events=[ev(silent=True)])
    # exact frame counts (non-integer lengths in 48 kHz samples)
    for tag, frames, rate, ch in (('a', 33333, 44100, 2), ('b', 100003, 44100, 2), ('c', 12345, 22050, 2),
                                  ('d', 77777, 48000, 2), ('e', 130, 32000, 2), ('f', 48001, 48000, 2),
                                  ('g', 9999, 24000, 1), ('h', 123457, 32000, 1)):
        add('frames_%s' % tag, events=[ev(frames=frames, rate=rate, channels=ch)])
    # mono at the other rates
    for r in (22050, 24000, 44100, 48000):
        add('mono_%d' % r, events=[ev(rate=r, channels=1)])
    add('len_60', events=[ev(seconds=60.0, rate=48000)])
    # two events in one bank
    add('two_events', events=[ev(name='video', seed=1), ev(name='other', seed=2, folders=('regui', 'template'))])
    add('two_events_folders', events=[ev(name='video', seed=1), ev(name='clip', seed=2, folders=('regui', 'other'))])
    # without spatialiser
    add('nospat', keep_spatialiser=False)
    # random guid pairs
    import random
    rng = random.Random(1234)
    for i in range(5):
        bg = '{%08x-%04x-%04x-%04x-%012x}' % (rng.getrandbits(32), rng.getrandbits(16), 0x4000 | rng.getrandbits(12),
                                             0x8000 | rng.getrandbits(14), rng.getrandbits(48))
        eg = '{%08x-%04x-%04x-%04x-%012x}' % (rng.getrandbits(32), rng.getrandbits(16), 0x4000 | rng.getrandbits(12),
                                             0x8000 | rng.getrandbits(14), rng.getrandbits(48))
        add('rand_%d' % i, bank_guid=bg, events=[ev(guid=eg)])
    # two independent banks that share every internal object GUID (loaded together by the harness)
    for tag, bg, eg in (('a', '{a1a1a1a1-1111-4111-8111-111111111111}', '{e1e1e1e1-1111-4111-8111-111111111111}'),
                        ('b', '{b2b2b2b2-2222-4222-8222-222222222222}', '{e2e2e2e2-2222-4222-8222-222222222222}')):
        add('pair_%s' % tag, bank_name='pair_%s' % tag, bank_guid=bg,
            events=[ev(name='clip_%s' % tag, folders=('regui', 'pair_%s' % tag), guid=eg, seed=3 if tag == 'a' else 4)])
    return out


def run_case(case, base):
    r = fp.build_case(case, base, '%s/%s' % (OUT, case.name))
    return case.name, r


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--only', default='')
    ap.add_argument('--jobs', type=int, default=4)
    ap.add_argument('--list', action='store_true')
    args = ap.parse_args()
    cs = cases()
    if args.list:
        for c in cs:
            print(c.name)
        return 0
    if args.only:
        want = set(args.only.split(','))
        cs = [c for c in cs if c.name in want]
    base = fp.default_base()
    fp.prepare_base(base)
    bad = 0
    with cf.ThreadPoolExecutor(args.jobs) as ex:
        for name, r in ex.map(lambda c: run_case(c, base), cs):
            ok = r.get('ok')
            print('%-20s %s' % (name, 'ok' if ok else 'FAILED'))
            if not ok:
                bad += 1
                print(r.get('log', '')[-800:])
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
