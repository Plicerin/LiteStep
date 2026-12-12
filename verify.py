"""Validate published files, in-page anchors and downloadable theme archives."""
from pathlib import Path
from html.parser import HTMLParser
from zipfile import ZipFile
from io import BytesIO
from urllib.parse import urlsplit
import os
import re

base = Path(__file__).resolve().parent / 'docs'
class Links(HTMLParser):
    def __init__(self):
        super().__init__()
        self.ids=set()
        self.links=[]
    def handle_starttag(self,tag,attrs):
        a=dict(attrs)
        if 'id' in a:
            assert a['id'] not in self.ids, a
            self.ids.add(a['id'])
        if tag=='img':
            assert 'alt' in a
        for k in ('href','src'):
            if a.get(k):
                self.links.append(a[k])
# Keep private names out of the repository, including the checker itself.
local_names = [os.environ.get(k, '') for k in ('USERNAME', 'COMPUTERNAME')]
def check_text(text):
    for name in local_names:
        if len(name) >= 4 and name.casefold() not in ('user','admin','root','test','runner','windows','desktop','litestep'):
            assert not re.search(r'(?<![\w-])' + re.escape(name) + r'(?![\w-])', text, re.I), 'Local identifier in site content'
    assert not re.search(r'(?i)([a-z]:[\\/]users[\\/]|@hotmail|codex-clipboard|internal-authoring|candidate-r2|AppData\\Local|chatgpt-conversation|github_pat_|ghp_)',text)
def check_zip(z):
    assert z.testzip() is None
    for k in z.namelist():
        assert '..' not in k and not k.startswith(('/', '\\')),k
        if k=='examples/Harbor.zip':
            check_zip(ZipFile(BytesIO(z.read(k))))
        else:
            assert Path(k).suffix in {'.md','.ini','.rc','.json'},k
            check_text(z.read(k).decode('utf-8-sig'))
docs={}
for f in base.rglob('*'):
    if f.is_dir(): continue
    suffix=f.suffix
    assert f.name=='.nojekyll' or suffix in {'.html','.txt','.css','.js','.svg','.png','.zip'}, f
    if suffix=='.zip':
        check_zip(ZipFile(f))
    elif suffix!='.png':
        text=f.read_text(encoding='utf-8')
        check_text(text)
        if suffix=='.html':
            p=Links()
            p.feed(text)
            docs[f.name]=p
        if suffix=='.css':
            for asset in re.findall(r'url\((.*?)\)',text):
                assert (f.parent/asset).is_file()
for name,page in docs.items():
    for link in page.links:
        url=urlsplit(link)
        if url.scheme:
            assert url.scheme=='https' and url.netloc=='github.com',link
        else:
            path=url.path or name
            assert (base/path).is_file(),(name,link)
            assert path in [f.relative_to(base).as_posix() for f in base.rglob('*')], (name,path)
            if url.fragment: assert url.fragment in docs[path].ids,(name,link)
# Three panel images appear in HTML. The other modes load from script on demand.
for panel in ('CPU','Memory','Disk'):
    for mode in ('inward','front','left','right'):
        asset = base/'assets'/'metrics'/f'{panel}-{mode}.png'
        assert asset.read_bytes().startswith(bytes.fromhex('89504e470d0a1a0a')), asset
print(len(docs),'pages,',sum(len(p.links) for p in docs.values()),'links and both downloads checked')
