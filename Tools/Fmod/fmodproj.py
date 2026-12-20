#!/usr/bin/env python3
"""FMOD Studio project generator shared by make_reference_banks.py and make_template.py.

Starts from the Scrap Mechanic workshop example project (stripped of its two bank assigned events and all
audio), adds a new master bank, event folders and any number of events that play one generated wav, and
builds it with fmodstudiocl.exe.  Every GUID is derived from fixed seeds so two builds of the same
description are byte identical.
"""
import math
import os
import random
import shutil
import struct
import subprocess
import sys
import uuid
import xml.etree.ElementTree as ET
from dataclasses import dataclass, field
from typing import List, Optional

FMOD_STUDIO_CL = r'C:/Program Files/FMOD SoundSystem/FMOD Studio 2.02.05/fmodstudiocl.exe'
WORKSHOP_FMOD = r'C:/Program Files (x86)/Steam/steamapps/workshop/content/387990/3854449708/FMOD'
EXAMPLE = WORKSHOP_FMOD + '/example'
GAME_DIR = r'C:/Program Files (x86)/Steam/steamapps/common/Scrap Mechanic'

GUI_BUS = '{42d715d3-eefa-4750-9be8-7d783cf693ae}'
EXAMPLE_EVENT = '{4fc31b8a-efe6-466e-9080-13d2959aa660}'      # cornade_countdown, source of the event template
OTHER_EVENT = '{61b63324-989f-4ab6-9312-6b85209c2c04}'        # sg_fire, also assigned to the example bank
EXAMPLE_BANK = '{86b2e6a1-1455-4de5-afb5-32ca9b43b49c}'
MASTER_EVENT_FOLDER = '{cc6dcf21-6ef2-4155-b850-ffe926524c42}'
MASTER_ASSET_FOLDER = '{9c1fa363-392c-4644-8495-0d880a1ebcaf}'
MASTER_PARAMETER_FOLDER = '{e51150d0-d5ee-099f-09bb-3ec6dfa4c0fc}'
MASTER_BANK_FOLDER = '{a606d1e8-5314-485d-81a9-4311f3882427}'
ENCODING_SETTING = '{7e91fbe7-3ee7-4e96-a4d7-26cc64ccbb4e}'
# internal objects of the example event that are dropped (second/third sounds, fades, automation points)
DROP_SOUNDS = ('{2e67749b-418e-419e-aaaf-e7ed1385477c}', '{ee0500c4-858a-40e2-9b8c-9b4d88d5a81f}')
KEEP_SOUND = '{806162a5-d1d2-4d40-9448-7f55a28c636b}'
SPATIALISER = '{ddbf4d91-361c-41d4-9c39-61afd47c4b0d}'
EVENT_MIXER_MASTER_CHAIN = '{f0d03520-0fc8-49dd-b7c7-4032db27c52c}'
NS = uuid.UUID('6f8d7f5e-0d7b-4d0a-9a53-2a6b3d1f0c11')


def det_guid(*parts):
    """Deterministic GUID string `{...}` from the given parts."""
    return '{%s}' % uuid.uuid5(NS, '/'.join(str(p) for p in parts))


@dataclass
class Audio:
    seconds: float = 1.0
    rate: int = 32000
    channels: int = 2
    seed: int = 1
    silent: bool = False
    name: str = 'audio'
    frames: Optional[int] = None


@dataclass
class ParamDef:
    """A local parameter of an event that drives one property of the event's master track.

    `points` are (parameter value, property value) pairs: the property is `volume` (dB) or `pitch` (semitones) and is interpolated
    linearly between the points (so a curve needs a point for every bend)."""
    name: str
    minimum: float
    maximum: float
    initial: float
    prop: str
    points: List[tuple]


@dataclass
class EventDef:
    name: str = 'video'
    folders: List[str] = field(default_factory=lambda: ['regui', 'template'])
    guid: Optional[str] = None
    audio: Audio = field(default_factory=Audio)
    params: List[ParamDef] = field(default_factory=list)


@dataclass
class Case:
    name: str = 'base'
    bank_name: str = 'refbase'
    bank_guid: Optional[str] = None
    events: List[EventDef] = field(default_factory=lambda: [EventDef()])
    encoding: int = 0
    sample_rate_mode: int = 1
    keep_spatialiser: bool = True


def make_wav_samples(a: Audio):
    """Deterministic test signal (chirp + tones + noise), interleaved int16 list."""
    n = a.frames if a.frames else int(round(a.seconds * a.rate))
    if a.silent:
        return [0] * (n * a.channels)
    rng = random.Random(a.seed)
    out = []
    rate = float(a.rate)
    f0 = 220.0 + 40.0 * (a.seed % 7)
    f1 = 2400.0
    ph = [0.0] * a.channels
    for i in range(n):
        t = i / rate
        frac = t / max(a.seconds, 1e-6)
        env = 0.55 + 0.2 * math.sin(2 * math.pi * 1.7 * t)
        for c in range(a.channels):
            f = (f0 * (1 + 0.37 * c)) + (f1 - f0) * frac
            ph[c] += 2 * math.pi * f / rate
            v = env * math.sin(ph[c]) + 0.12 * math.sin(2 * math.pi * 97.0 * (c + 1) * t) + 0.02 * (rng.random() - 0.5)
            out.append(int(max(-1.0, min(1.0, v)) * 12000))
    return out


def write_wav(path, a: Audio):
    samples = make_wav_samples(a)
    data = struct.pack('<%dh' % len(samples), *samples)
    with open(path, 'wb') as f:
        f.write(b'RIFF' + struct.pack('<I', 36 + len(data)) + b'WAVE')
        f.write(b'fmt ' + struct.pack('<IHHIIHH', 16, 1, a.channels, a.rate, a.rate * a.channels * 2, a.channels * 2, 16))
        f.write(b'data' + struct.pack('<I', len(data)) + data)
    return samples


def xml_header():
    return '<?xml version="1.0" encoding="UTF-8"?>\n'


def write_xml(path, root):
    ET.indent(root, '\t')
    s = ET.tostring(root, encoding='unicode')
    with open(path, 'w', encoding='utf-8', newline='\n') as f:
        f.write(xml_header() + s + '\n')


def new_objects(*objs):
    root = ET.Element('objects', {'serializationModel': 'Studio.02.02.00'})
    for o in objs:
        root.append(o)
    return root


def obj(cls, id_, props=None, rels=None):
    o = ET.Element('object', {'class': cls, 'id': id_})
    for k, v in (props or {}).items():
        p = ET.SubElement(o, 'property', {'name': k})
        ET.SubElement(p, 'value').text = str(v)
    for k, dests in (rels or {}).items():
        r = ET.SubElement(o, 'relationship', {'name': k})
        for d in dests:
            ET.SubElement(r, 'destination').text = d
    return o


def prepare_base(base_dir):
    """Create the pruned example project (once)."""
    if os.path.isdir(base_dir):
        return
    ignore_events = {'%s.xml' % OTHER_EVENT, '%s.xml' % EXAMPLE_EVENT}

    def ignore(d, names):
        d = d.replace('\\', '/')
        if d.endswith('/Assets'):
            return list(names)
        if d.endswith('/Metadata/AudioFile'):
            return list(names)
        if d.endswith('/Metadata/Event'):
            return [n for n in names if n in ignore_events]
        if d.endswith('/Metadata/Bank'):
            return list(names)
        return []

    shutil.copytree(EXAMPLE, base_dir, ignore=ignore)
    os.makedirs(base_dir + '/Assets', exist_ok=True)
    os.makedirs(base_dir + '/Metadata/AudioFile', exist_ok=True)
    os.makedirs(base_dir + '/Metadata/Bank', exist_ok=True)


def make_event_xml(ev_guid, name, folder_guid, bank_guid, audiofile_guid, length, seed, keep_spatialiser, out_bus=GUI_BUS, params=()):
    """Event definition derived from the example event, one SingleSound, no fades, routed to the GUI bus."""
    tree = ET.parse(EXAMPLE + '/Metadata/Event/' + EXAMPLE_EVENT + '.xml')
    root = tree.getroot()
    drop = set(DROP_SOUNDS)
    for o in list(root):
        c, i = o.get('class'), o.get('id')
        if i in drop or c in ('FadeCurve', 'AutomationPoint'):
            drop.add(i)
            root.remove(o)
    if not keep_spatialiser:
        drop.add(SPATIALISER)
        for o in list(root):
            if o.get('id') == SPATIALISER:
                root.remove(o)
    external = {folder_guid, bank_guid, out_bus, audiofile_guid, ev_guid}
    for o in root:
        c = o.get('class')
        i = o.get('id')
        for rel in list(o.findall('relationship')):
            rname = rel.get('name')
            for d in list(rel.findall('destination')):
                if d.text in drop:
                    rel.remove(d)
            if c == 'SingleSound' and rname in ('fadeInCurve', 'fadeOutCurve'):
                o.remove(rel)
        if c == 'Event':
            o.set('id', ev_guid)
            for p in o.findall('property'):
                if p.get('name') == 'name':
                    p.find('value').text = name
            for rel in o.findall('relationship'):
                if rel.get('name') == 'folder':
                    rel.find('destination').text = folder_guid
                elif rel.get('name') == 'banks':
                    rel.find('destination').text = bank_guid
        if c == 'MixerInput':
            for rel in o.findall('relationship'):
                if rel.get('name') == 'output':
                    rel.find('destination').text = out_bus
        if i == KEEP_SOUND:
            for p in o.findall('property'):
                if p.get('name') == 'start':
                    o.remove(p)
                elif p.get('name') == 'length':
                    p.find('value').text = repr(float(length))
            for rel in o.findall('relationship'):
                if rel.get('name') == 'audioFile':
                    rel.find('destination').text = audiofile_guid
    # fresh GUID for every internal object (and every reference to it)
    mapping = {}

    def remap(g):
        if g in external or g is None:
            return g
        if g not in mapping:
            mapping[g] = det_guid('event', seed, g)
        return mapping[g]

    for o in root:
        if o.get('class') != 'Event':
            o.set('id', remap(o.get('id')))
        for d in o.iter('destination'):
            d.text = remap(d.text)
    add_parameters(root, ev_guid, params)
    return new_objects(*list(root))


def param_preset_guid(name):
    return det_guid('parameter-preset', name)


def game_parameter_guid(name):
    return det_guid('game-parameter', name)


def add_parameters(root, ev_guid, params):
    """Gives the event its parameters and one automator on the master track for each (volume or pitch of the whole event)."""
    if not params:
        return
    event = next(o for o in root if o.get('class') == 'Event')
    master = next(o for o in root if o.get('class') == 'EventMixerMaster')
    parameters = next(r for r in event.findall('relationship') if r.get('name') == 'parameters')
    automators = ET.SubElement(master, 'relationship', {'name': 'automators'})
    for p in params:
        preset = game_parameter_guid(p.name)    # the proxy and the curve name the GameParameter of the preset, not the preset itself
        proxy = det_guid('proxy', ev_guid, p.name)
        automator = det_guid('automator', ev_guid, p.name)
        curve = det_guid('curve', ev_guid, p.name)
        ET.SubElement(parameters, 'destination').text = proxy
        ET.SubElement(automators, 'destination').text = automator
        points = [det_guid('point', ev_guid, p.name, i) for i in range(len(p.points))]
        root.append(obj('ParameterProxy', proxy, None, {'preset': [preset]}))
        root.append(obj('Automator', automator, {'nameOfPropertyBeingAutomated': p.prop}, {'automationCurves': [curve]}))
        root.append(obj('AutomationCurve', curve, None, {'parameter': [preset], 'automationPoints': points}))
        for guid, (position, value) in zip(points, p.points):
            root.append(obj('AutomationPoint', guid, {'position': repr(float(position)), 'value': repr(float(value))}))


def parameter_preset_objects(p):
    """The ParameterPreset (and its GameParameter) a ParamDef is made of: a local parameter, not exposed globally."""
    preset = param_preset_guid(p.name)
    game = game_parameter_guid(p.name)
    return new_objects(
        obj('ParameterPreset', preset, {'name': p.name}, {'folder': [MASTER_PARAMETER_FOLDER], 'parameter': [game]}),
        obj('GameParameter', game, {'minimum': repr(float(p.minimum)), 'maximum': repr(float(p.maximum)), 'initialValue': repr(float(p.initial))}))


def build_case(case: Case, base_dir, out_dir, build=True, quiet=True):
    """Materialize and build one case into out_dir/project; returns dict of file paths."""
    proj = out_dir + '/project'
    if os.path.isdir(out_dir):
        shutil.rmtree(out_dir, ignore_errors=True)
    shutil.copytree(base_dir, proj)
    md = proj + '/Metadata'
    bank_guid = case.bank_guid or det_guid('bank')
    write_xml(md + '/Bank/%s.xml' % bank_guid,
              new_objects(obj('Bank', bank_guid, {'name': case.bank_name, 'isMasterBank': 'true'},
                              {'folder': [MASTER_BANK_FOLDER]})))
    # encoding
    enc_path = md + '/EncodingSetting/%s.xml' % ENCODING_SETTING
    t = ET.parse(enc_path)
    for o in t.getroot().iter('object'):
        for p in o.findall('property'):
            if p.get('name') == 'encodingFormat':
                p.find('value').text = str(case.encoding)
            if p.get('name') == 'sampleRateMode':
                p.find('value').text = str(case.sample_rate_mode)
    write_xml(enc_path, t.getroot())

    folder_guids = {}
    expected = {}
    for ei, ev in enumerate(case.events):
        parent = MASTER_EVENT_FOLDER
        for depth, fname in enumerate(ev.folders):
            key = tuple(ev.folders[:depth + 1])
            if key not in folder_guids:
                g = det_guid('folder', *key)
                folder_guids[key] = g
                write_xml(md + '/EventFolder/%s.xml' % g,
                          new_objects(obj('EventFolder', g, {'name': fname}, {'folder': [parent]})))
            parent = folder_guids[key]
        a = ev.audio
        wav_name = '%s%d.wav' % (a.name, ei)
        samples = write_wav(proj + '/Assets/' + wav_name, a)
        af = det_guid('audiofile', ei)
        write_xml(md + '/AudioFile/%s.xml' % af,
                  new_objects(obj('AudioFile', af,
                                  {'assetPath': wav_name, 'frequencyInKHz': repr(a.rate / 1000.0),
                                   'channelCount': a.channels, 'length': repr(len(samples) / a.channels / a.rate)},
                                  {'masterAssetFolder': [MASTER_ASSET_FOLDER]})))
        ev_guid = ev.guid or det_guid('eventid', ei)
        os.makedirs(md + '/ParameterPreset', exist_ok=True)
        for p in ev.params:
            write_xml(md + '/ParameterPreset/%s.xml' % param_preset_guid(p.name), parameter_preset_objects(p))
        write_xml(md + '/Event/%s.xml' % ev_guid,
                  make_event_xml(ev_guid, ev.name, parent, bank_guid, af, len(samples) / a.channels / a.rate,
                                 'ev%d' % ei, case.keep_spatialiser, params=ev.params))
        expected[ei] = dict(path='event:/' + '/'.join(ev.folders + [ev.name]), wav=proj + '/Assets/' + wav_name,
                            guid=ev_guid)
    # an empty asset folder entry is required by AudioFile.masterAssetFolder; kept from the base project
    res = dict(project=proj, bank=proj + '/Build/Banks/%s.bank' % case.bank_name,
               strings=proj + '/Build/Banks/%s.strings.bank' % case.bank_name,
               bank_guid=bank_guid, events=expected)
    if build:
        cp = subprocess.run([FMOD_STUDIO_CL, '-build', proj + '/ScrapMechanic.fspro'], capture_output=True, text=True)
        res['log'] = cp.stdout + cp.stderr
        res['ok'] = cp.returncode == 0 and os.path.isfile(res['bank'])
        if not quiet:
            print(res['log'])
    return res


def default_base():
    return os.environ.get('FMODREF_BASE', 'C:/tmp/fmodref/_base')


if __name__ == '__main__':
    base = default_base()
    prepare_base(base)
    r = build_case(Case(), base, 'C:/tmp/fmodref/base', quiet=False)
    print(r['ok'], r['bank'])
