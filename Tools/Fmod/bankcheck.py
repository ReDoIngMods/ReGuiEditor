#!/usr/bin/env python3
"""Bank test harness: loads banks with the game's own FMOD DLLs and renders the event non-realtime.

  bankcheck.py <bank> <strings> <eventPath> <source.wav|-> [options]

Loads the game's core banks (Master Bank, Master Bank.strings), then <bank> and <strings> (and every
--extra BANK,STRINGS pair), looks up <eventPath> (an `event:/...` path, or a GUID with --guid), plays one
instance for length + 0.2 s with FMOD_OUTPUTTYPE_WAVWRITER_NRT and compares the rendered mix with
<source.wav> (`-` = only check the event and its length).

Pass: event found, audible length within 20 ms of the source, normalized cross-correlation peak >= 0.98
(--min-corr, 0.95 for IMA ADPCM).  Exit code 0 = pass, 1 = fail, 2 = FMOD error (code printed).
"""
import argparse
import ctypes
import os
import struct
import sys
import tempfile
import wave

import numpy as np

GAME = os.environ.get('SM_GAME_DIR', r'C:/Program Files (x86)/Steam/steamapps/common/Scrap Mechanic')
FMOD_HEADER_VERSION = 0x00020205          # FMOD_VERSION of the game's DLLs (2.02.05)
FMOD_OK = 0
# values below are verified by the successful run of this harness against the game's DLLs
OUTPUTTYPE_WAVWRITER_NRT = 5
SPEAKERMODE_STEREO = 3
STUDIO_INIT_SYNCHRONOUS_UPDATE = 4
INIT_NORMAL = 0
LOAD_BANK_NORMAL = 0

ERRORS = {1: 'BADCOMMAND', 13: 'FILE_BAD', 17: 'FILE_ENDOFDATA', 18: 'FILE_NOTFOUND', 19: 'FORMAT', 20: 'HEADER_MISMATCH',
          26: 'INITIALIZATION', 28: 'INTERNAL', 30: 'INVALID_HANDLE', 31: 'INVALID_PARAM', 38: 'MEMORY', 46: 'NOTREADY',
          67: 'UNINITIALIZED', 68: 'UNSUPPORTED', 69: 'VERSION', 70: 'EVENT_ALREADY_LOADED', 74: 'EVENT_NOTFOUND',
          75: 'STUDIO_UNINITIALIZED', 76: 'STUDIO_NOT_LOADED', 77: 'INVALID_STRING', 79: 'NOT_LOCKED'}


class FmodError(Exception):
    def __init__(self, what, code):
        super().__init__('%s failed: FMOD result %d (%s)' % (what, code, ERRORS.get(code, '?')))
        self.code = code


class Fmod:
    def __init__(self, game_dir=GAME):
        d = os.path.join(game_dir, 'Release')
        os.add_dll_directory(d)
        self.core = ctypes.WinDLL(os.path.join(d, 'fmod.dll'))
        self.studio = ctypes.WinDLL(os.path.join(d, 'fmodstudio.dll'))
        P = ctypes.POINTER
        vp, ci, cu, cs = ctypes.c_void_p, ctypes.c_int, ctypes.c_uint, ctypes.c_char_p

        def f(lib, name, *args):
            fn = getattr(lib, name)
            fn.restype = ci
            fn.argtypes = list(args)
            return fn

        s, c = self.studio, self.core
        self.Create = f(s, 'FMOD_Studio_System_Create', P(vp), cu)
        self.GetCore = f(s, 'FMOD_Studio_System_GetCoreSystem', vp, P(vp))
        self.Initialize = f(s, 'FMOD_Studio_System_Initialize', vp, ci, cu, cu, cs)
        self.LoadBankFile = f(s, 'FMOD_Studio_System_LoadBankFile', vp, cs, cu, P(vp))
        self.GetEvent = f(s, 'FMOD_Studio_System_GetEvent', vp, cs, P(vp))
        self.Update = f(s, 'FMOD_Studio_System_Update', vp)
        self.Flush = f(s, 'FMOD_Studio_System_FlushCommands', vp)
        self.Release = f(s, 'FMOD_Studio_System_Release', vp)
        self.EdGetLength = f(s, 'FMOD_Studio_EventDescription_GetLength', vp, P(ci))
        self.EdGetPath = f(s, 'FMOD_Studio_EventDescription_GetPath', vp, cs, ci, P(ci))
        self.EdCreate = f(s, 'FMOD_Studio_EventDescription_CreateInstance', vp, P(vp))
        self.EdLoadSampleData = f(s, 'FMOD_Studio_EventDescription_LoadSampleData', vp)
        self.FlushSampleLoading = f(s, 'FMOD_Studio_System_FlushSampleLoading', vp)
        self.EiStart = f(s, 'FMOD_Studio_EventInstance_Start', vp)
        self.EiSetParameter = f(s, 'FMOD_Studio_EventInstance_SetParameterByName', vp, cs, ctypes.c_float, ci)
        self.EiRelease = f(s, 'FMOD_Studio_EventInstance_Release', vp)
        self.BankEventCount = f(s, 'FMOD_Studio_Bank_GetEventCount', vp, P(ci))
        self.BankEventList = f(s, 'FMOD_Studio_Bank_GetEventList', vp, P(vp), ci, P(ci))
        self.SetOutput = f(c, 'FMOD_System_SetOutput', vp, ci)
        self.SetSoftwareFormat = f(c, 'FMOD_System_SetSoftwareFormat', vp, ci, ci, ci)
        self.GetDspBufferSize = f(c, 'FMOD_System_GetDSPBufferSize', vp, P(cu), P(ci))

    @staticmethod
    def ok(what, code):
        if code != FMOD_OK:
            raise FmodError(what, code)


def read_wav(path):
    """Return (rate, float32 array [frames, channels]) for 16 bit PCM or 32 bit float wav."""
    with open(path, 'rb') as fh:
        d = fh.read()
    if d[:4] != b'RIFF':
        raise ValueError('not a wav: %s' % path)
    o = 12
    fmt = None
    data = None
    while o + 8 <= len(d):
        cid = d[o:o + 4]
        sz = struct.unpack_from('<I', d, o + 4)[0]
        if cid == b'fmt ':
            fmt = struct.unpack_from('<HHIIHH', d, o + 8)
        elif cid == b'data':
            data = d[o + 8:o + 8 + sz]
            break
        o += 8 + sz + (sz & 1)
    tag, ch, rate, _, _, bits = fmt
    if tag == 1 and bits == 16:
        a = np.frombuffer(data[:len(data) // 2 * 2], dtype='<i2').astype(np.float32) / 32768.0
    elif tag == 3 and bits == 32:
        a = np.frombuffer(data[:len(data) // 4 * 4], dtype='<f4').astype(np.float32)
    else:
        raise ValueError('unsupported wav format tag=%d bits=%d' % (tag, bits))
    n = len(a) // ch
    return rate, a[:n * ch].reshape(n, ch)


def resample(x, r_from, r_to):
    if r_from == r_to:
        return x
    n_out = int(round(len(x) * r_to / r_from))
    t = np.arange(n_out) * (r_from / r_to)
    return np.interp(t, np.arange(len(x)), x).astype(np.float32)


def ncc_peak(a, b, max_lag):
    """Best normalized cross-correlation of reference b against signal a: max over lag in [0, len(a)-len(b)]
    (capped at max_lag) of sum(a[lag+i]*b[i]) / sqrt(sum(a[lag:lag+len(b)]^2) * sum(b^2)). Returns (peak, lag)."""
    a = a.astype(np.float64)
    b = b.astype(np.float64)
    la, lb = len(a), len(b)
    if la < lb:
        a = np.concatenate([a, np.zeros(lb - la)])
        la = lb
    size = 1
    while size < la + lb:
        size *= 2
    cc = np.fft.irfft(np.fft.rfft(a, size) * np.conj(np.fft.rfft(b, size)), size)
    top = min(la - lb, max_lag)
    vals = cc[:top + 1]
    ca = np.concatenate([[0.0], np.cumsum(a * a)])
    ea = ca[lb:lb + top + 1] - ca[:top + 1]
    den = np.sqrt(ea * float(np.sum(b * b)))
    r = np.where(den > 0, vals / np.where(den > 0, den, 1.0), -2.0)
    k = int(np.argmax(r))
    return float(r[k]), k


def audible_span(x, rate, rel=0.2, win_ms=5.0):
    """First/last time (s) where the 5 ms RMS envelope exceeds `rel` of its peak (ignores quiet effect tails)."""
    w = max(1, int(rate * win_ms / 1000.0))
    e = np.sqrt(np.convolve(x.astype(np.float64) ** 2, np.ones(w) / w, mode='same'))
    pk = e.max()
    if pk <= 1e-6:
        return None
    idx = np.nonzero(e > rel * pk)[0]
    return idx[0] / rate, (idx[-1] + 1) / rate


def render(fm, bank_pairs, event_ref, out_wav, core_banks=True, extra_seconds=0.2, by_guid=False, verbose=False,
           mix_rate=48000, params=()):
    """Load banks, play the event once in NRT mode into out_wav (with the parameters set before it starts). Returns dict with length etc."""
    vp = ctypes.c_void_p
    system = vp()
    fm.ok('Studio::System::create', fm.Create(ctypes.byref(system), FMOD_HEADER_VERSION))
    core = vp()
    fm.ok('getCoreSystem', fm.GetCore(system, ctypes.byref(core)))
    fm.ok('setSoftwareFormat', fm.SetSoftwareFormat(core, mix_rate, SPEAKERMODE_STEREO, 0))
    fm.ok('setOutput', fm.SetOutput(core, OUTPUTTYPE_WAVWRITER_NRT))
    fm.ok('Studio::System::initialize', fm.Initialize(system, 128, STUDIO_INIT_SYNCHRONOUS_UPDATE, INIT_NORMAL,
                                                       out_wav.encode('mbcs')))
    info = {}
    try:
        files = []
        if core_banks:
            gb = os.path.join(GAME, 'Data', 'Audio', 'Banks')
            files += [os.path.join(gb, 'Master Bank.bank'), os.path.join(gb, 'Master Bank.strings.bank')]
        for b, s in bank_pairs:
            files += [b, s]
        for p in files:
            h = vp()
            fm.ok('loadBankFile(%s)' % os.path.basename(p),
                  fm.LoadBankFile(system, p.encode('mbcs'), LOAD_BANK_NORMAL, ctypes.byref(h)))
            if verbose:
                n = ctypes.c_int()
                fm.BankEventCount(h, ctypes.byref(n))
                print('loaded %s (%d events)' % (os.path.basename(p), n.value))
        ed = vp()
        fm.ok('getEvent(%s)' % event_ref, fm.GetEvent(system, event_ref.encode('utf-8'), ctypes.byref(ed)))
        length = ctypes.c_int()
        fm.ok('getLength', fm.EdGetLength(ed, ctypes.byref(length)))
        info['length_ms'] = length.value
        # Sample data loads on its own thread, outside the non-realtime clock; without this the render starts late, in proportion to the sample size.
        fm.ok('loadSampleData', fm.EdLoadSampleData(ed))
        fm.ok('flushSampleLoading', fm.FlushSampleLoading(system))
        inst = vp()
        fm.ok('createInstance', fm.EdCreate(ed, ctypes.byref(inst)))
        for name, value in params:
            fm.ok('setParameter(%s)' % name, fm.EiSetParameter(inst, name.encode('utf-8'), value, 0))
        fm.ok('start', fm.EiStart(inst))
        bufsize = ctypes.c_uint()
        nbuf = ctypes.c_int()
        fm.ok('getDSPBufferSize', fm.GetDspBufferSize(core, ctypes.byref(bufsize), ctypes.byref(nbuf)))
        updates = int((length.value / 1000.0 + extra_seconds) * mix_rate / bufsize.value) + 3
        info['updates'] = updates
        for _ in range(updates):
            fm.ok('update', fm.Update(system))
        fm.EiRelease(inst)
        fm.Update(system)
    finally:
        fm.Release(system)
    return info


def list_bank_events(fm, bank_pairs):
    """Return event paths found in the given banks (loaded after the core banks)."""
    vp = ctypes.c_void_p
    system = vp()
    fm.ok('create', fm.Create(ctypes.byref(system), FMOD_HEADER_VERSION))
    core = vp()
    fm.ok('core', fm.GetCore(system, ctypes.byref(core)))
    fm.ok('output', fm.SetOutput(core, 4))
    fm.ok('init', fm.Initialize(system, 32, STUDIO_INIT_SYNCHRONOUS_UPDATE, INIT_NORMAL, None))
    out = []
    try:
        gb = os.path.join(GAME, 'Data', 'Audio', 'Banks')
        files = [os.path.join(gb, 'Master Bank.bank'), os.path.join(gb, 'Master Bank.strings.bank')]
        handles = []
        for b, s in bank_pairs:
            files += [b, s]
        for p in files:
            h = vp()
            fm.ok('load ' + p, fm.LoadBankFile(system, p.encode('mbcs'), LOAD_BANK_NORMAL, ctypes.byref(h)))
            handles.append(h)
        for h in handles[2:]:
            n = ctypes.c_int()
            fm.ok('count', fm.BankEventCount(h, ctypes.byref(n)))
            if n.value:
                arr = (vp * n.value)()
                got = ctypes.c_int()
                fm.ok('list', fm.BankEventList(h, arr, n.value, ctypes.byref(got)))
                for i in range(got.value):
                    buf = ctypes.create_string_buffer(512)
                    r = ctypes.c_int()
                    fm.ok('path', fm.EdGetPath(arr[i], buf, 512, ctypes.byref(r)))
                    out.append(buf.value.decode('utf-8'))
    finally:
        fm.Release(system)
    return out


def check(bank, strings, event_path, source_wav, extras=(), by_guid=False, min_corr=0.98, verbose=True, params=()):
    """Returns (ok, message dict)."""
    fm = Fmod()
    tmp = tempfile.mkdtemp(prefix='bankcheck_')
    out_wav = os.path.join(tmp, 'render.wav')
    pairs = [(bank, strings)] + list(extras)
    res = {'event': event_path}
    try:
        mix_rate = 48000
        if source_wav not in (None, '-'):
            mix_rate = read_wav(source_wav)[0]      # mix at the source rate: no resampling, sample exact comparison
        info = render(fm, pairs, event_path, out_wav, by_guid=by_guid, verbose=verbose, mix_rate=mix_rate, params=params)
    except FmodError as e:
        res['error'] = str(e)
        res['code'] = e.code
        return False, res
    res.update(info)
    res['length_s'] = info['length_ms'] / 1000.0
    if source_wav in (None, '-'):
        res['pass'] = True
        return True, res
    rate_o, out = read_wav(out_wav)
    rate_s, src = read_wav(source_wav)
    res['render_rate'] = rate_o
    ok = True
    corrs = []
    spans = []
    for ch in range(min(src.shape[1], out.shape[1])):
        s = resample(src[:, ch], rate_s, rate_o)
        o = out[:, ch]
        r, lag = ncc_peak(o, s, int(2.0 * rate_o))
        corrs.append(r)
        spans.append(audible_span(o, rate_o))
    if src.shape[1] == 1 and out.shape[1] >= 1:
        pass
    res['corr'] = [round(float(c), 5) for c in corrs]
    sp = audible_span(resample(src[:, 0], rate_s, rate_o), rate_o)
    res['source_span'] = sp
    res['render_span'] = spans[0]
    if spans[0] is None or sp is None:
        res['pass'] = False
        res['why'] = 'no audio rendered'
        return False, res
    dur_o = spans[0][1] - spans[0][0]
    dur_s = sp[1] - sp[0]
    res['audible_s'] = round(dur_o, 4)
    res['source_s'] = round(dur_s, 4)
    if abs(dur_o - dur_s) > 0.020:
        ok = False
        res['why'] = 'audible length differs by %.1f ms' % ((dur_o - dur_s) * 1000)
    if min(corrs) < min_corr:
        ok = False
        res['why'] = res.get('why', '') + ' correlation %.4f < %.2f' % (min(corrs), min_corr)
    res['pass'] = ok
    return ok, res


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('bank')
    ap.add_argument('strings')
    ap.add_argument('event')
    ap.add_argument('source')
    ap.add_argument('--extra', action='append', default=[], help='BANK,STRINGS additional pair to load')
    ap.add_argument('--guid', action='store_true', help='event argument is a GUID string')
    ap.add_argument('--min-corr', type=float, default=0.98)
    ap.add_argument('--param', action='append', default=[], help='NAME=VALUE parameter set on the instance before it starts')
    ap.add_argument('--quiet', action='store_true')
    a = ap.parse_args()
    extras = [tuple(x.split(',')) for x in a.extra]
    params = [(x.split('=')[0], float(x.split('=')[1])) for x in a.param]
    ok, res = check(a.bank, a.strings, a.event, a.source, extras, a.guid, a.min_corr, verbose=not a.quiet, params=params)
    print(('PASS' if ok else 'FAIL'), res)
    if not ok and 'code' in res:
        return 2
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main())
