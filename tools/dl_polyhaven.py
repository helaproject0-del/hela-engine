import os, sys, json, urllib.request
from concurrent.futures import ThreadPoolExecutor

H = {'User-Agent': 'HelaEngine/1.0'}
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'assets', 'models', 'polyhaven')
IDS = sys.argv[1:]

def get(url):
    return urllib.request.urlopen(urllib.request.Request(url, headers=H), timeout=60).read()

def fetch(url, path):
    if os.path.exists(path) and os.path.getsize(path) > 0:
        return
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, 'wb') as f:
        f.write(get(url))

def do(aid):
    try:
        d = os.path.join(ROOT, aid)
        if os.path.exists(os.path.join(d, aid + '_1k.gltf')):
            return aid, 'cached'
        files = json.loads(get(f'https://api.polyhaven.com/files/{aid}'))
        g = files['gltf']['1k']['gltf']
        fetch(g['url'], os.path.join(d, aid + '_1k.gltf'))
        jobs = [(v['url'], os.path.join(d, k)) for k, v in g.get('include', {}).items()]
        for u, p in jobs:
            fetch(u, p)
        return aid, 'ok'
    except Exception as e:
        return aid, f'FAIL {e}'

with ThreadPoolExecutor(6) as ex:
    for r in ex.map(do, IDS):
        print(*r)
