"""Render from native Parts and publish their actual saved parameter values."""
import argparse
import configparser
from datetime import datetime, timezone
import importlib.util
import json
import math
from pathlib import Path
import struct
from heating_families import families

ROOT = Path(__file__).resolve().parents[1]
LIB = ROOT/'config/lib/02-ENGINEERING-TABLES'


def helper(name):
    spec = importlib.util.spec_from_file_location(name, ROOT/'tools'/(name+'.py'))
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def render(native, source, kind, output, values, row):
    d = float(values['PIPE_OD'][''])
    q = math.sqrt(.5)
    if kind=='tube':
        a = min(1.,d/130)
        c,s = math.cos(a),math.sin(a)
        h,v,depth = [-s,c,0],[0,0,1],[c,s,0]
        width,height = 200*s+d*c,d
        x,y = 0,0
    elif kind=='elbow':
        r = float(values['BEND_RADIUS'][''])
        h,v,depth = [0,q,-q],[q,.5,.5],[q,-.5,-.5]
        width,height = 2*q*r+d,r*(q-.5)+d
        x,y = 0,r*(q+.5)/2
    else:
        z = 2. if kind=='gasket' else row[5] if kind in ('flange','gasket') else row[3]+row[5]+row[2]-math.sqrt(
            (row[5]-row[4])**2-(d/2-row[2]-row[4])**2)
        sign = 1 if kind in ('flange','gasket') else -1
        h,v,depth = [1,0,0],[0,sign*q,q],[0,-q,sign*q]
        width,height = (row[3] if kind in ('flange','gasket') else d),0
        height = (width+z)*q
        x,y = 0,q*z/2
    scale = min(90/width,65/height)
    original = source.read_bytes()
    doc = next(i['id'] for i in native.run('open',path=str(source)) if i['active'])
    native.run('new',type='drawing',name='heating-preview')
    sheet = native.run('drawing.sheet.list')['items'][0]
    cx,cy = sheet['width_mm']/2,sheet['height_mm']/2
    native.run('drawing.view.create',sheet=sheet['sheet'],source=doc,scale=scale,
               camera=dict(horizontal=h,vertical=v,depth=depth),
               x_mm=cx+x*scale,y_mm=cy-y*scale,display_style='shaded_with_edges')
    output.parent.mkdir(exist_ok=True,parents=True)
    native.run('export.image',path=str(output),sheet=sheet['sheet'],dpi=81.28,
               crop_mm=[cx-50,cy-37.5,100,75])
    native.run('close',discard=True)
    native.run('close')
    assert struct.unpack('>II',output.read_bytes()[16:24])==(320,240)
    assert source.read_bytes()==original


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cli',type=Path,required=True)
    parser.add_argument('--evidence',type=Path,required=True)
    parser.add_argument('--publish',action='store_true')
    parser.add_argument('--only',default='',help='Only render filenames with this prefix')
    args = parser.parse_args()
    base = args.evidence.resolve()
    api = helper('generate-fastener-library')
    ini = helper('install-fastener-library')
    for key,model in families():
        if not Path(key).name.startswith(args.only):
            continue
        source = LIB/key
        folder = source.parent
        native = configparser.RawConfigParser()
        native.read(source,encoding='utf-8-sig')
        values = json.loads(native['UserParameterValues']['data'])
        assert float(values['mass'][''])>0
        path = base/(source.name+'.png')
        runtime = api.Native(args.cli.resolve(),base/source.stem,
            settings_extra='\n[Paths]\nTemplates='+(ROOT/'config/templates').as_posix()+'\n')
        try:
            render(runtime,source,model['kind'],path,values,model['rows'][0])
        finally:
            runtime.close()
        if not args.publish:
            continue
        index = folder/'0000-index'
        preview = index/'thumbnails'/path.name
        preview.parent.mkdir(parents=True,exist_ok=True)
        preview.write_bytes(path.read_bytes())
        stamp = datetime.fromtimestamp(source.stat().st_mtime, timezone.utc).isoformat(timespec='milliseconds').replace('+00:00','Z')
        parts = {}
        for param in ('name','standard','material','stock','quantity','mass'):
            for language,value in values[param].items():
                parts[source.stem+'\\'+param+('\\'+language if language else '')] = value
        files = {source.stem+'\\'+k:v for k,v in dict(Path=source.name,Provider='zima-cad',
            ModifiedUtc=stamp,Thumbnail=preview.relative_to(folder).as_posix()).items()}
        ini.update_ini(index/'metadata.ini',dict(Parts=parts,Files=files))


if __name__=='__main__':
    main()
