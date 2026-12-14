"""Serve Shrine's prepared multiline/code fixture to the Petafab atlas example."""
import argparse
import copy
import json
import math
import os
import re
import socket
import struct
import subprocess
import sys
import tempfile
from pathlib import Path
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("shrine_plan", type=Path)
parser.add_argument("socket_dir", type=Path)
parser.add_argument("--verify-retention", action="store_true")
parser.add_argument("--middle-column", action="store_true")
parser.add_argument("--scale-counts", type=int, nargs="+", help="Verify and serve repeated status siblings at these counts")
args = parser.parse_args()
if args.scale_counts:
    if not all(1 <= n <= 512 for n in args.scale_counts):
        parser.error("scale counts must be between 1 and 512")
    args.middle_column = True
D = args.socket_dir.resolve()
D.mkdir(exist_ok=True, parents=True)
ROOT = args.shrine_plan.resolve()
sys.path[:0] = [str(ROOT/'x'),str(ROOT/'extras/x')]
import test_runner as runner
from fixture_sources import materialize
wisp = os.environ['WISP']
runtime = tempfile.TemporaryDirectory(prefix='shrine-panel-', dir=D)
work = Path(runtime.name)
materialize(ROOT, ROOT/'extras', work/'src', ['goo'], native_tests=True)
runner.copy_template(runner.stage(wisp, False, 300), work/'snap')
setup = """(#bind std (#module std))
(#import std)
(#bind opt (#module plangrm))
(Install opt:compileP6)
(#bind source (#module foil-source))
(#bind fixture (#module foil-test-context))
(#bind driver (#module foil-new-env))
(define (functions ignored)
  (define built (source:compile (fixture:files 0 ["goo_app/prepared_tests"]) 0 "goo_app/prepared_tests"))
  (define subject (driver:perc-subject (_1 built)))
  [(driver:source-entry-val ["goo_prepared_tests" "multiline_display"] subject)
   (driver:source-entry-val ["goo_prepared_tests" "multiline_paragraph"] subject)])"""
# Run a resident PLAN function, outside the Reaver command interpreter. The host
# writes one atomic pipe request and waits for its response before writing another.
script = work/'src/panel-service.rvr'
if args.middle_column:
    setup = setup.replace('"multiline_display"', '"middle_column_display"')
service_source = setup + """
(#bind reef (#module reef))
(define (serve fs)
  (define input (Input 256))
  (define msg (reef:bignat-to-text input))
  (define arg (Rsh msg 8))
  (If (Le input 1) 0
    (Seq (Print (If (Eq (Mod msg 256) 70) ((_0 fs) arg)
          ((_1 fs) (Mod arg (Lsh 1 64)) (Rsh arg 64))))
      (Seq (Print 10) (serve fs)))))
(#run (serve (functions 0)))
"""
if args.scale_counts:
    service_source = service_source.replace('"middle_column_display"', '"sibling_column_display"').replace('((_0 fs) arg)', '((_0 fs) (Mod arg 65536) (Rsh arg 16))')
script.write_text(service_source)
proc = subprocess.Popen([wisp,'--file-root',str(work/'src'),'snap','root','_','panel-service.rvr'],
    cwd=work,stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=open(D/'service.log','w'))
def evaluate(request):
    proc.stdin.write(request)
    proc.stdin.flush()
    raw = proc.stdout.readline()
    if not raw:
        raise RuntimeError('Wisp service closed its output; see service.log')
    return json.loads(raw)

def full_display(line, count=None):
    prefix = struct.pack('<H', count) if count is not None else b''
    return evaluate(b'F' + prefix + line.encode('ascii'))

def code_node(display):
    return next(n for n in display['nodes'] if n['id']=='code' and n['parentId']=='multiline')

font_metrics = json.loads((ROOT/'extras/mounts/goo/profile/profile.json').read_text())['fonts']

def baseline_offset(node):
    style = node['textStyle']
    metrics = font_metrics[style['fontId']]['verticalMetrics']
    return style['lineHeight']/2 + style['fontSize'] * ((metrics['ascent'] - metrics['descent']) / metrics['unitsPerEm']) / 2

class RetainedPanel:
    def __init__(self, line, count=None, snapshot=None):
        self.count = count
        self.display = copy.deepcopy(snapshot) if snapshot is not None else full_display(line, count)
        self.node = code_node(self.display)
        self.parent = next(n for n in self.display['nodes'] if n['id'] == self.node['parentId'])
        self.following = self.display['nodes'][self.display['nodes'].index(self.node)+1:]
        self.below = self.following[0] if self.following else None
        self.base_height = self.node['box']['height']
        self.base_parent_height = self.parent['box']['height']
        self.base_status_y = self.below['box']['y'] if self.below else 0
        self.sibling_shift = 0
        self.first = line
        self.last_patch = False
        self.resized = False
        if self.node['textStyle']['fontSHA256'] != '15d73e236388b3f8f7703dc4ff04a9ec41e095d01d94bd6d243f908e3172e41b':
            raise ValueError('Unexpected Goo font')

    def single_run_paragraph(self):
        lines = self.node['lines']
        return len(lines) == 2 and all(len(row['runs']) == 1 for row in lines)

    def resize(self, count):
        # The fixed-width column keeps the edited child at the same top.
        # Reflow the edited paragraph, then translate the unchanged suffix
        # from its original layout so repeated resizes cannot accumulate drift.
        node = self.node
        lines = node['lines']
        box = node['box']
        style = node['textStyle']
        leading, inset = style['lineHeight'], style['insetY']
        offset = baseline_offset(node)
        suffix = lines.pop()
        del lines[count:]
        while len(lines) < count:
            lines.append(copy.deepcopy(lines[0]))
        lines.append(suffix)
        for i, row in enumerate(lines):
            y = box['y'] + (inset / 2 + i * leading)
            baseline = y + offset
            for item in (row, *row['runs']):
                item['box']['y'] = y
                item['baseline'] = baseline
        box['height'] = inset + len(lines) * leading
        self.sibling_shift = box['height'] - self.base_height
        self.parent['box']['height'] = self.base_parent_height + self.sibling_shift
        self.display['height'] = self.parent['box']['height']
        self.resized = True

    @property
    def status_y(self):
        return self.base_status_y + self.sibling_shift

    def resolved_for_check(self):
        # Only the layout oracle needs an absolute-coordinate tree.
        display = copy.deepcopy(self.display)
        for sibling in display['nodes'][len(display['nodes']) - len(self.following):]:
            sibling['box']['y'] += self.sibling_shift
            for row in sibling['lines']:
                for item in (row, *row['runs']):
                    item['box']['y'] += self.sibling_shift
                    item['baseline'] += self.sibling_shift
        return display

    def edit(self, line):
        self.last_patch = False
        self.resized = False
        if line == self.first:
            return
        n = self.node
        lines = n['lines']
        measured = evaluate(b'L' + struct.pack('<d', n['box']['width']) + line.encode('ascii'))
        if measured is not None:
            fragments = measured if isinstance(measured, list) else [(line, measured)]
            if len(fragments) + 1 != len(lines):
                self.resize(len(fragments))
            for row, (text, width) in zip(lines, fragments):
                if row['text'] == text and row['box']['width'] == width:
                    continue
                row['text'] = text
                row['box']['width'] = width
                if not text:
                    row['runs'] = []
                    continue
                if not row['runs']:
                    run = copy.deepcopy(lines[-1]['runs'][0])
                    run.update(box=row['box'].copy(), textX=row['textX'], baseline=row['baseline'])
                    row['runs'] = [run]
                run = row['runs'][0]
                run['text'] = text
                run['box']['width'] = width
            payload = line + '\n' + lines[-1]['text']
            n['semantics']['label'] = n['payload'] = n['textRuns'][0]['lang']['en']['txt'] = payload
            self.first = line
            self.last_patch = True
            return
        self.__init__(line, self.count)

def same_layout(actual, expected, field=None):
    # Changing the order of double additions can change the last few bits.
    if field in ('y', 'baseline', 'height') and isinstance(expected, (int, float)):
        return abs(actual - expected) < 1e-8
    if isinstance(expected, dict):
        return actual.keys() == expected.keys() and all(same_layout(actual[k], v, k) for k, v in expected.items())
    if isinstance(expected, list):
        return len(actual) == len(expected) and all(same_layout(a, b) for a, b in zip(actual, expected))
    return actual == expected

def packet(node, paragraph=False):
    box, paint = node['box'], node['paint']
    runs = [r for line in node['lines'] for r in line['runs']]
    def color(css):
        assert re.fullmatch(r'#[0-9a-fA-F]{6}',css)
        return int(css[1:],16)
    if paragraph:
        runs = [r for row in node['lines'][:-1] for r in row['runs']]
        data = bytearray(struct.pack('=I', len(runs)))
    else:
        data = bytearray(struct.pack('=5f4I', box['width'], box['height'], paint['corners']['radius'],
        paint['border']['width'],node['textStyle']['fontSize'],color(paint['background']['color']),
        color(paint['border']['color']),color(paint['foreground']),len(runs)))
    for run in runs:
        text = run['text'].encode('ascii')
        data.extend(struct.pack('=3fI',run['textX']-box['x'],run['baseline']-box['y'],run['box']['width'],len(text)))
        data.extend(text)
    return data

def sibling_masks(display):
    from PIL import Image, ImageDraw, ImageFont
    data = bytearray()
    for name in ('body', next(n['id'] for n in display['nodes'] if n['role']=='status')):
        node = next(n for n in display['nodes'] if n['id'] == name)
        b = node['box']
        image = Image.new('L', (int(b['width']*2), math.ceil(b['height']*2)))
        draw = ImageDraw.Draw(image)
        font_path = ROOT/'extras/mounts/goo/profile/goo-Sans400.ttf'
        font = ImageFont.truetype(str(font_path), round(node['textStyle']['fontSize']*2))
        for row in node['lines']:
            for run in row['runs']:
                draw.text(((run['textX']-b['x'])*2, (run['baseline']-b['y'])*2), run['text'], fill=255, font=font, anchor='ls', features=['-kern','-liga'])
        marker = node['paint'].get('marker')
        if marker:
            diameter = marker['diameter']*2
            y = (node['lines'][0]['baseline'] - b['y'])*2 - diameter
            draw.ellipse((0,y,diameter-1,y+diameter-1),fill=255)
        data.extend(struct.pack('=3I',image.width,image.height,int(node['paint']['foreground'][1:],16)))
        data.extend(image.tobytes())
    return data

sock = D/'panel.sock'
bound = False
try:
    if args.scale_counts:
        initial = 'x' * 20
        snapshots = {}
        for n in args.scale_counts:
            retained = RetainedPanel(initial, n)
            snapshots[n] = copy.deepcopy(retained.display)
            assert len(retained.following) == n
            checks = []
            identities = tuple(map(id,retained.following))
            for line in (initial+'x',initial):
                retained.edit(line)
                oracle = full_display(line,n) if line != initial else snapshots[n]
                assert retained.last_patch and same_layout(retained.resolved_for_check(), oracle), (n,line)
                assert tuple(map(id,retained.following)) == identities
                checks.append({'rows':n,'edit':line,'first_y':retained.status_y,
                               'last_y':retained.following[-1]['box']['y'] + retained.sibling_shift,'parent_height':retained.display['height'],
                               'visible':sum(180+node['box']['y']+retained.sibling_shift < 1200 for node in retained.following)})
            (D/f'checked-{n}.json').write_text(json.dumps(checks,indent=2))
            print(f'{n} siblings matched full Shrine layout in both states',flush=True)
    else:
        initial = 'let answer = 42'
        retained = RetainedPanel(initial)
        if args.middle_column:
            (D/'initial-display.json').write_text(json.dumps(retained.display, indent=2))
        (D/'initial-node.json').write_text(json.dumps(retained.node, indent=2))
        if args.verify_retention:
            cases = [(initial + c) for c in 'abcdefghijklmnopqrstuvwxyz0123456789']
            cases += [initial, 'x' * 20, 'x' * 21, 'x' * 28, initial, '', 'a', 'a  b', ' a ', initial]
            checks = []
            cases += ['x' * n for n in (20, 21, 20, 41, 40, 81, 127, 1, 20, 21, 20)]
            siblings = [(i,n) for i,n in enumerate(retained.display['nodes']) if n['id'] in ('body','status')]
            for text in cases:
                retained.edit(text)
                oracle = full_display(text)
                if not same_layout(retained.resolved_for_check(), oracle):
                    (D/'mismatch.json').write_text(json.dumps([text,retained.resolved_for_check(),oracle]))
                    raise AssertionError(text)
                assert all(retained.display['nodes'][i] is n for i,n in siblings)
                parent = next(n for n in retained.display['nodes'] if n['id'] == 'multiline')
                checks.append(dict(text=text, patch=retained.last_patch, parent_height=parent['box']['height'],
                                   below_y=retained.status_y if retained.below else None, panel_height=retained.node['box']['height'], lines=len(retained.node['lines'])))
            assert all(c['patch'] for c in checks[:36])
            edge, wrap, same_height, unwrap = checks[37:41]
            assert wrap['patch'] and wrap['parent_height'] > edge['parent_height']
            assert same_height['patch'] and same_height['parent_height'] == wrap['parent_height']
            assert unwrap['patch'] and unwrap['parent_height'] == edge['parent_height']
            (D/'retention-checks.json').write_text(json.dumps(checks, indent=2))
    with socket.socket(socket.AF_UNIX) as listener:
        os.chdir(D)
        listener.bind('panel.sock')
        bound = True
        listener.listen()
        print(f'Prepared multiline/code. Listening at {sock}', flush=True)
        while True:
            client, _ = listener.accept()
            retained = None
            with client, client.makefile('rb') as lines:
                count = None
                if args.scale_counts:
                    selection = lines.readline(8).strip()
                    if not selection.isdigit() or int(selection) not in snapshots:
                        continue
                    count = int(selection)
                for raw in lines:
                    if len(raw) > 128 or not raw.endswith(b'\n'):
                        break
                    text = raw[:-1].decode('ascii')
                    previous_simple = retained is not None and retained.single_run_paragraph()
                    if retained is None:
                        retained = RetainedPanel(text, count, snapshots[count] if count and text == initial else None)
                    else:
                        retained.edit(text)
                    try:
                        if args.middle_column:
                            header = struct.pack('=3f', retained.parent['box']['height'], retained.node['box']['y'], retained.status_y)
                            if count and not retained.last_patch:
                                header += struct.pack('=I', count) + struct.pack(f'={count}f', *(n['box']['y'] - retained.base_status_y for n in retained.following))
                            if not retained.last_patch:
                                header += sibling_masks(retained.display)
                            client.sendall(((b'O' if retained.last_patch else b'A') if count else (b'M' if retained.last_patch else b'C')) + header + packet(retained.node))
                        elif retained.resized:
                            client.sendall(b'H' + packet(retained.node))
                        elif retained.last_patch and retained.single_run_paragraph() and previous_simple:
                            client.sendall(b'L' + struct.pack('=f',retained.node['lines'][0]['box']['width']))
                        elif retained.last_patch:
                            client.sendall(b'P' + packet(retained.node, paragraph=True))
                        else:
                            client.sendall(b'F' + packet(retained.node))
                    except BrokenPipeError:
                        break
finally:
    if bound:
        sock.unlink(missing_ok=True)
    proc.terminate()
    proc.wait()
    runtime.cleanup()
