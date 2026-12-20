#!/usr/bin/env python3
"""Build the committed bank template (development only, needs FMOD Studio 2.02.05).

Creates the template project the same way as make_reference_banks.py (the Scrap Mechanic workshop example project
without its events and audio, plus one master bank `regui_template` and the event
`event:/regui/template/video` that plays one second of silence, stereo, 32 kHz, PCM16, is routed to the
core GUI bus and has the parameters `regui_volume` and `regui_pitch` that drive the volume and pitch of the event), builds it with fmodstudiocl.exe and writes

  Data/Fmod/VideoTemplate.bank
  Data/Fmod/VideoTemplate.strings.bank
  Data/Fmod/VideoTemplate.json

The banks contain the mixer metadata of the example project but no samples (the one second of silence is
replaced by the writer).  Rebuild them only by running this script:

  make_template.py [--out DIR]
"""
import argparse
import json
import os
import shutil
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import fmodproj as fp  # noqa: E402

BANK_NAME = 'regui_template'
BANK_GUID = '{6c1f0a57-92d4-4b3e-8a71-d0b25e3c4f19}'
EVENT_GUID = '{3b8e5d12-47a9-4c60-9e0f-a1d7c2b6845e}'
EVENT_PATH = 'event:/regui/template/video'
SAMPLE_RATE = 32000
CHANNELS = 2
PCM_ENCODING = 0          # EncodingSetting.encodingFormat: 0 PCM, 1 FADPCM, 2 XMA, 3 Vorbis, 5 Opus (found in make_reference_banks.py)


# The two parameters of the soundtrack. Scripts set them with Effect:setParameter, which the effect set forwards (its audio part lists them).
#   regui_volume: a factor, 0 to 2 (1 is the sound as converted). The points are the factor in dB: 20 * log10(factor), with the lowest at -80 dB.
#   regui_pitch:  semitones, -24 to 24: it plays the sound faster and higher or slower and lower (a factor of 2 is 12 semitones).
VOLUME_POINTS = [(0.0, -80.0), (0.01, -40.0), (0.05, -26.02), (0.1, -20.0), (0.2, -13.98), (0.3, -10.46), (0.5, -6.02), (0.7, -3.1),
                 (0.85, -1.41), (1.0, 0.0), (1.5, 3.52), (2.0, 6.02)]
PARAMETERS = [
    fp.ParamDef(name='regui_volume', minimum=0.0, maximum=2.0, initial=1.0, prop='volume', points=VOLUME_POINTS),
    fp.ParamDef(name='regui_pitch', minimum=-24.0, maximum=24.0, initial=0.0, prop='pitch', points=[(-24.0, -24.0), (24.0, 24.0)]),
]


def template_case():
    ev = fp.EventDef(name='video', folders=['regui', 'template'], guid=EVENT_GUID,
                     audio=fp.Audio(seconds=1.0, rate=SAMPLE_RATE, channels=CHANNELS, silent=True, name='template'), params=PARAMETERS)
    return fp.Case(name='template', bank_name=BANK_NAME, bank_guid=BANK_GUID, events=[ev], encoding=PCM_ENCODING,
                   keep_spatialiser=False)


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    ap = argparse.ArgumentParser()
    ap.add_argument('--out', default=os.path.normpath(os.path.join(here, '..', '..', 'Data', 'Fmod')))
    ap.add_argument('--work', default='C:/tmp/fmodref/_template')
    args = ap.parse_args()

    base = fp.default_base()
    fp.prepare_base(base)
    res = fp.build_case(template_case(), base, args.work)
    if not res.get('ok'):
        print(res.get('log', ''))
        return 1
    os.makedirs(args.out, exist_ok=True)
    shutil.copyfile(res['bank'], os.path.join(args.out, 'VideoTemplate.bank'))
    shutil.copyfile(res['strings'], os.path.join(args.out, 'VideoTemplate.strings.bank'))
    meta = {
        'fmodVersion': '2.02.05',
        'bankName': BANK_NAME,
        'eventPath': EVENT_PATH,
        'sampleRate': SAMPLE_RATE,
        'channels': CHANNELS,
        'codec': 'pcm16',
        'parameters': [p.name for p in PARAMETERS],
    }
    with open(os.path.join(args.out, 'VideoTemplate.json'), 'w', encoding='utf-8', newline='\n') as f:
        json.dump(meta, f, indent='\t')
        f.write('\n')
    for n in ('VideoTemplate.bank', 'VideoTemplate.strings.bank', 'VideoTemplate.json'):
        print(n, os.path.getsize(os.path.join(args.out, n)), 'bytes')
    return 0


if __name__ == '__main__':
    sys.exit(main())
