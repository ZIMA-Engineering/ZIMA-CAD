"""Stage straight factory stock on either side of the original section.

Use the command host on private copies. Preserve document and feature identities.
The factory folder and independently inserted copies are never edited here.
"""
import argparse
import configparser
import hashlib
import importlib.util
import json
import math
from pathlib import Path
import shutil

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('render', ROOT/'tools/render-stock-library.py')
render = importlib.util.module_from_spec(spec)
spec.loader.exec_module(render)
LABELS = dict(zip(('cs','en','de','fr','ru','pl','it'), render.stock.angles.LABELS['L']))


def read(path):
    ini = configparser.RawConfigParser()
    ini.read(path, encoding='utf-8-sig')
    return ini


def prepare(api, source, directory):
    run = api.run
    before = read(source)
    entries = json.loads(before['Document']['dimension_identifiers'])['entries']
    lengths = [next(e for e in entries if e['key']==f'parameter:side{i}_length') for i in (0,1)]
    feature = lengths[0]['owner']
    assert lengths[1]['owner']==feature
    positive,negative = ('d'+str(e['number']) for e in lengths)
    path = directory/source.name
    assert not path.exists()
    directory.mkdir(parents=True,exist_ok=True)
    shutil.copyfile(source,path)
    run('open',path=str(path))
    if path.name.endswith('-L1000.prtz'):
        name = path.name.replace('-L1000.prtz','-L200.prtz')
        renamed = run('rename_file',name=name)
        assert renamed['updated_paths']==[renamed['path']] and Path(renamed['path'])==directory/name
        path = directory/name
    def parameters():
        return run('feature.get',container=feature)['parameters']
    def set_lengths(a,b):
        sides = parameters()['sides']
        for side,length in zip(sides,(a,b)):
            side.update(operation='extrude',length=length)
        run('feature.set',container=feature,parameters={'sides':sides})
    initial = parameters()
    assert not initial['symmetric'] and initial['sides'][0]['operation']=='extrude'
    assert initial['sides'][1]['operation']=='none' and initial['sides'][0]['length']==1000
    run('regenerate')
    original = run('document.relations.get')
    area = original['model_values']['model.volume']/1000
    assert area>0 and original['parameters']['stock'].endswith('1000')
    lines = original['relations'].splitlines()
    formula = f'L = {positive} + {negative}'
    run('document.relations.set',relations='')
    rows = run('document.parameters.get')['parameters']
    total = next((p for p in rows if p['key']=='L'),None)
    if total is None:
        i = next(i for i,v in enumerate(lines) if v.startswith('stock = '))
        assert lines[i].endswith(' & '+positive)
        lines[i] = lines[i][:-len(positive)]+'L'
        lines.insert(i,formula)
        total = dict(key='L',values={'':'200'})
        rows.append(total)
    else:
        lines[lines.index(positive+' = L')] = formula
    total['labels'] = LABELS
    run('document.parameters.set',parameters=rows)
    set_lengths(100,100)
    run('document.relations.set',relations='\n'.join(lines)+'\n')

    def check(a,b):
        run('regenerate')
        assert not run('history.list')['calculation_errors']
        current = parameters()
        assert {k:v for k,v in current.items() if k!='sides'}=={k:v for k,v in initial.items() if k!='sides'}
        assert [(s['operation'],s['length']) for s in current['sides']]==[('extrude',a),('extrude',b)]
        rel = run('document.relations.get')
        values = rel['parameters']
        model = rel['model_values']
        assert formula in rel['relations'].splitlines()
        assert float(values['L'])==a+b and values['stock']==original['parameters']['stock'][:-4]+str(a+b),values
        assert values['material']==original['parameters']['material']
        assert math.isclose(model['material.density'],7850e-9,rel_tol=1e-12)
        assert math.isclose(model['model.volume'],area*(a+b),rel_tol=1e-8)
        assert math.isclose(model['model.mass'],area*(a+b)*7850e-9,rel_tol=1e-8)
        assert abs(float(values['mass'])-model['model.mass'])<=0.0005001
        refs = run('reference.list',kind='face',owner=feature)['items']
        ends = [run('reference.get',**ref) for ref in refs if ref['key'].startswith(('start:','end:'))]
        axis = ends[0]['surface']['axis']
        direction = tuple(-x for x in axis)
        z = [sum(x*y for x,y in zip(f['surface']['origin'],direction)) for f in ends
             if f['surface']['kind']=='plane' and math.isclose(f['area_mm2'],area,rel_tol=1e-8)]
        assert z and abs(max(z)-a)<1e-7 and abs(min(z)+b)<1e-7,(source,z,a,b)
        return model['model.mass']

    mass = check(100,100)
    for a,b in [(135,100),(135,75),(100,100)]:
        set_lengths(a,b)
        check(a,b)
    run('save')
    run('close')
    saved = read(path)
    for key in ('document_id','dimension_identifiers'):
        assert saved['Document'][key]==before['Document'][key],key
    persisted = json.loads(saved['UserParameterValues']['data'])
    assert persisted['L']['']=='200' and abs(float(persisted['mass'][''])-mass)<=0.0005001
    run('open',path=str(path))
    assert math.isclose(check(100,100),mass,rel_tol=1e-10)
    run('close',discard=True)
    return path,dict(mass_kg=mass,area_mm2=area,relation=formula,feature=feature)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--library', type=Path, required=True, help='Read-only snapshot of the one-sided 1000 mm library')
    parser.add_argument('--stage',type=Path,required=True)
    parser.add_argument('--cli',type=Path,required=True)
    parser.add_argument('--sample',action='store_true')
    parser.add_argument('--batch',type=int,default=0)
    parser.add_argument('--batches',type=int,default=1)
    args = parser.parse_args()
    library = args.library.resolve(strict=True)
    stage = args.stage.resolve()
    if not library.is_dir() or library in stage.parents or not 0 <= args.batch < args.batches:
        parser.error('Use a separate staging directory, a source directory and a valid batch index.')
    stage.mkdir(exist_ok=False,parents=True)
    models = sorted(p for p in library.rglob('*.prtz') if '01-SHEETS' not in p.parts)
    if args.sample:
        models = list({p.parent:p for p in models}.values())
    manifest = {}
    for source in models[args.batch::args.batches]:
        relative = source.relative_to(library)
        print(relative,flush=True)
        digest = hashlib.sha256(source.read_bytes()).hexdigest()
        api = render.stock.angles.api.Native(args.cli.resolve(),stage/'evidence'/source.stem,
            settings_extra='\n[Paths]\nTemplates='+(ROOT/'config/templates').as_posix()+'\n')
        try:
            path,result = prepare(api,source,stage/'models'/relative.parent)
            preview = path.parent/'0000-index/thumbnails'/(path.name+'.png')
            if source.name.endswith('-L1000.prtz'):
                render.thumbnail(api,path,preview)
        finally:
            api.close()
        assert digest==hashlib.sha256(source.read_bytes()).hexdigest()
        manifest[relative.as_posix()] = dict(**result,filename=path.name,original=digest,
            sha256=hashlib.sha256(path.read_bytes()).hexdigest())
        (stage/'manifest.json').write_text(json.dumps(manifest,indent=2)+'\n',encoding='utf-8')


if __name__=='__main__':
    main()
