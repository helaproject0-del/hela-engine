import os, sys, json, urllib.request
from concurrent.futures import ThreadPoolExecutor
H = {'User-Agent': 'HelaEngine/1.0'}
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'assets', 'textures', 'polyhaven')

def get(u):
    return urllib.request.urlopen(urllib.request.Request(u, headers=H), timeout=90).read()

def do(aid):
    try:
        f = json.loads(get(f'https://api.polyhaven.com/files/{aid}'))
        out = []
        for key, name in (('Diffuse', 'diff'), ('nor_gl', 'nor'), ('Rough', 'rough')):
            m = f.get(key)
            if not m:
                continue
            url = m['1k']['jpg']['url']
            p = os.path.join(ROOT, aid, f'{aid}_{name}.jpg')
            os.makedirs(os.path.dirname(p), exist_ok=True)
            if not os.path.exists(p):
                open(p, 'wb').write(get(url))
            out.append(name)
        return aid, out
    except Exception as e:
        return aid, f'FAIL {e}'

with ThreadPoolExecutor(5) as ex:
    for r in ex.map(do, sys.argv[1:]):
        print(*r)
