"""Build the native 350Z movie with the rims of a JSON list: rims.py RIMS.json OUT_DIR SOURCE.swf

RIMS.json is like rims_example.json. SOURCE.swf comes from `python mc3_swf.py swf vs_vp_350z_04.pck --out DIR`. OUT_DIR must not exist; it gets flash.pck (old format, for the PC
comparison) and vs_vp_350z_04.pck (native). Only the lists in the first frame change.
"""
import sys,json,re,subprocess
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parent))
import uic
import mc3_swf as reader
baker=uic.baker

FIELDS = ('Names', 'Status', 'Price', 'Brand')
FRAME_SCRIPT = Path('frame_1/DoAction.as')
STOCK = 'whl_rm_350z_04'

def parse_arrays(script):
    result = {}
    for field in FIELDS:
        name = '_global.Rims' + field
        pattern = r'(?m)^' + re.escape(name) + r'\s*=\s*new Array\(([^\n]*)\);$'
        matches = list(re.finditer(pattern, script))
        if not matches:
            raise ValueError(f'Missing {name}')
        match = matches[-1]
        values = json.loads('[' + match[1] + ']')
        if not values:
            assignments = re.findall(r'(?m)^' + re.escape(name) +
                r'\["(\d+)"\]\s*=\s*("(?:[^"\\]|\\.)*");', script[match.end():])
            if [int(index) for index, _ in assignments] != list(range(len(assignments))):
                raise ValueError(f'Unexpected indexed array {name}')
            values = [json.loads(value) for _,value in assignments]
        result[field] = (match.span(1), values)
    if len({len(values) for _, values in result.values()}) != 1:
        raise ValueError('The game catalogue arrays have different lengths')
    return result

def select(script, ids):
    arrays = parse_arrays(script)
    known = arrays['Names'][1]
    if len(set(known)) != len(known):
        raise ValueError('Duplicate IDs in the game catalogue')
    missing = [item for item in ids if item not in known]
    if missing:
        raise ValueError(f'{len(missing)} rims are not in this movie (it has {len(known)}): {missing[:5]}')
    if (not isinstance(ids, list) or len(ids) < 7
            or not all(isinstance(item, str) and item in known for item in ids)
            or len(set(ids)) != len(ids) or ids[0] != STOCK):
        raise ValueError(f'Select at least seven unique stock IDs and keep {STOCK} first')
    indices = [known.index(item) for item in ids]
    assignments = []
    for field, (_, values) in arrays.items():
        value = ','.join(json.dumps(values[index], ensure_ascii=True) for index in indices)
        assignments.append(f'_global.Rims{field} = new Array({value});')
    rim_target = r'_global\.Rims(?:Names|Status|Price|Brand)(?:\["\d+"\]|\.length)?'
    assignment = re.compile(r'^'+rim_target+r'\s*=\s*(?:new Array\(.*\)|"(?:[^"\\]|\\.)*"|\d+);$')
    retained = [line for line in script.splitlines() if not assignment.fullmatch(line)]
    if any(re.search(rim_target,line) for line in retained):
        raise ValueError('The initializer also reads the rim arrays')
    return '\n'.join(retained).rstrip() + '\n' + '\n'.join(assignments) + '\n'

def export(ffdec, source, directory):
    subprocess.run([ffdec, '-onerror', 'abort', '-export', 'script',
                    str(directory), str(source)], check=True, stdout=subprocess.DEVNULL)
    return (directory / 'scripts' / FRAME_SCRIPT).read_text(encoding='utf-8-sig')

def main(config,out,source):
    data=json.loads(Path(config).read_text(encoding='utf-8-sig'));out=Path(out).resolve();out.mkdir(parents=True)
    if set(data)-{'rims'}: raise SystemExit('Only "rims" is supported here; found %s'%sorted(data))
    edited=select(export(reader.FFDEC,source,out/'original'),data['rims'])
    script=out/'edits'/FRAME_SCRIPT;script.parent.mkdir(parents=True);script.write_text(edited,encoding='utf-8')
    swf=out/'movie.swf'
    subprocess.run([reader.FFDEC,'-onerror','abort','-importScript',str(source),str(swf),str(out/'edits')],check=True,stdout=subprocess.DEVNULL)
    want=[v for _,v in parse_arrays(edited).values()];got=[v for _,v in parse_arrays(export(reader.FFDEC,swf,out/'compiled')).values()]
    if want!=got: raise SystemExit('the compiled movie does not hold the requested list')
    image=baker.Builder(baker.FromSwf(swf.read_bytes(),swf.name).model()).image('packed')
    if baker.check_image(image,'vs_vp_350z_04.pck'): raise SystemExit('bad movie')
    (out/'flash.pck').write_bytes(image);native=uic.compile_pck(image,'vs_vp_350z_04.pck');(out/'vs_vp_350z_04.pck').write_bytes(native)
    print(len(data['rims']),'rims,',len(native),'bytes')
if __name__=='__main__':
    if len(sys.argv)!=4: raise SystemExit(__doc__)
    main(*sys.argv[1:])
