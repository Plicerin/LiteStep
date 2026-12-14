"""Build the LiteStep Pages site offline from the public theme kit and editorial copy."""
from pathlib import Path
from zipfile import ZipFile
from markdown_it import MarkdownIt
from html import escape, unescape
import re
import json

root = Path(__file__).resolve().parent
out = root / 'docs'
kit = ZipFile(out / 'downloads/LiteStep-Theme-Kit-v1.zip')
assert kit.read('examples/Harbor.zip') == (out/'downloads/Harbor.zip').read_bytes()
md = MarkdownIt('commonmark', {'html': False}).enable('table')
repo = 'https://github.com/Plicerin/LiteStep'
pages = [
    ('first-look','Announcement','Introducing SLATE','A first look at LiteStep for Windows 11 and the road to release.'),
    ('getting-started','Desktop','First run','Check requirements, preview the shell and find the workspace and audio controls.'),
    ('compatibility','Desktop','Compatibility','See which Windows applications, display setups and optional modules are supported.'),
    ('recovery','Desktop','Recovery','Return to Explorer, bypass startup and restore a previous build or settings backup.'),
    ('create-a-theme','Themes','Make your first theme','Build Quiet Coast in the editor or start with a short text file.', 'Create-a-theme.md'),
    ('examples','Themes','Theme examples','Compare button states, clock designs, window frames and display scaling.', 'Theme-Author-Examples-v1.md'),
    ('porting','Themes','Port an older theme','Recreate a classic design with the current theme format.'),
    ('theme-spec','Reference','Desktop theme spec 1.1','Look up every v1 setting, accepted value and default.', 'Theme-Spec-v1.md'),
    ('packages','Reference','Theme packages','Bundle resources, declare artwork and validate a portable ZIP.', 'Theme-Package-v1.md'),
    ('decorations','Reference','Window decorations','Define title bars, tabs and caption buttons in decoration.ini.', 'Decoration-Theme-Spec-v1.md'),
    ('runtime','Reference','Desktop behavior','Understand how the runtime draws the bar and manages shared controls.', 'Theme-Runtime-v1.md'),
]
links = {p[4]:p[0]+'.html' for p in pages if len(p)>4}
links.update({'examples/Harbor.zip':'downloads/Harbor.zip','examples/theme-v1/':'downloads/LiteStep-Theme-Kit-v1.zip','examples/theme-v1/example-harbor/theme.rc':'harbor.html'})
arrows={'right':'M4 12h16m-7-7 7 7-7 7','go':'M5 19 19 5M6 5h13v13','down':'M12 3v13m-6-6 6 6 6-6M4 16v5h16v-5','zoom':'M4 10V4h6m4 0h6v6m0 4v6h-6m-4 0H4v-6','book':'M12 6Q8 3 2 5v15q6-2 10 1 4-3 10-1V5q-6-2-10 1v15','search':'M17 17l5 5M18 10a8 8 0 1 1-16 0 8 8 0 1 1 16 0'}
def icon(key):
    return f'<svg aria-hidden="true" width="18" height="18" viewBox="0 0 24 24" stroke="currentColor" stroke-width="1.7" stroke-linecap="round" stroke-linejoin="round" fill="none"><path d="{arrows[key]}"/></svg>'
brand = '<a class="brand" href="index.html"><img src="assets/step.svg" width="35" height="31" alt="">LiteStep</a>'
def emit(slug,title,desc,main,section='Documentation'):
    nav = ''.join(f'<a href="{url}.html"'+ (' aria-current="page"' if name==section else '') +f'>{name}</a>' for url,name in [('index','Overview'),('themes','Themes'),('docs','Documentation'),('first-look','News')])
    html=f"""<!doctype html>
<html lang="en"><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>{escape(title)} · LiteStep</title><meta name="description" content="{escape(desc)}">
<meta property="og:title" content="{escape(title)}"><meta property="og:description" content="{escape(desc)}">
<meta property="og:image" content="https://plicerin.github.io/LiteStep/assets/slate.png">
<meta name="theme-color" content="#0c131b"><link rel="icon" href="assets/step.svg">
<link rel="stylesheet" href="assets/site.css"><script src="assets/site.js" defer></script></head>
<body class="{slug}"><a class="skip" href="#main">Skip to content</a>
<header><div class="wrap">{brand}<nav aria-label="Main">{nav}</nav><a class="github" href="{repo}">GitHub {icon('go')}</a></div></header>
<main id="main">{main}</main>
<footer><div class="wrap">{brand}<span>Windows 11 x64 · Beta 1</span><a href="docs.html">Docs</a><a href="credits.html">Credits &amp; licenses</a><a href="{repo}">GitHub {icon('go')}</a></div></footer></body></html>"""
    (out/f'{slug}.html').write_text(html,encoding='utf-8')

def render(source):
    for old,new in links.items():
        source=source.replace(']('+old+')',']('+new+')')
    title,body=source.strip().split('\n',1)
    markup=md.render(body)
    toc=[]
    def heading(m):
        label=unescape(re.sub('<[^>]*>','',m[1]))
        slug=re.sub('[^a-z0-9]+','-',label.lower()).strip('-')
        toc.append(f'<a href="#{slug}">{escape(label)}</a>')
        return f'<h2 id="{slug}">{m[1]}</h2>'
    markup=re.sub(r'<h2>(.*?)</h2>',heading,markup).replace('<table>','<div class="table" tabindex="0"><table>').replace('</table>','</table></div>')
    return escape(title.lstrip('# ')), markup, ''.join(toc)

def row(slug,name,desc):
    return f'<a class="row" href="{slug}.html"><span><b>{name}</b><small>{desc}</small></span>{icon("right")}</a>'
def guide(slug,group,name,desc,src,nextpage=None):
    title,markup,toc=render(src)
    ctx=f'<a href="docs.html">Documentation</a> / {group}'
    rail=f'<aside><a href="docs.html">← All documents</a><div class="rail">{toc}</div><a href="themes.html">Theme kit {icon("right")}</a></aside>'
    tail='<div class="next"><span class="label">Next up</span>'+row(nextpage[0],*nextpage[2:4])+'</div>' if nextpage else ''
    emit(slug,name,desc,f'<div class="wrap article">{rail}<article><div class="label">{ctx}</div><h1>{title}</h1>{markup}{tail}</article></div>','News' if slug=='first-look' else 'Documentation')
    return unescape(re.sub(r'<[^>]*>', ' ',markup)).lower().split()

index={}
for i,(slug,group,name,desc,*file) in enumerate(pages):
    src=kit.read(file[0]).decode('utf-8-sig') if file else (root/'content'/f'{slug}.md').read_text(encoding='utf-8-sig')
    index[slug]=' '.join(guide(slug,group,name,desc,src,pages[(i+1)%len(pages)]))
guide('harbor','Examples','Harbor source','Harbor theme.rc, ready to copy.', '# Harbor source\n\n[Download Harbor.zip](downloads/Harbor.zip) or copy this into `theme.rc` and keep the folder name `example-harbor`.\n\n~~~text\n'+kit.read('examples/theme-v1/example-harbor/theme.rc').decode('utf-8-sig')+'\n~~~',pages[4])
guide('credits','Project','Credits and licenses','Project credits and license boundaries.',(root/'content/credits.md').read_text(encoding='utf8'))
catalog=''
for group in dict.fromkeys(p[1] for p in pages):
    catalog+=f'<section><h2>{group}</h2><div>'+''.join(row(p[0],*p[2:4]) for p in pages if p[1]==group)+'</div></section>'
emit('docs','Documentation','Browse LiteStep setup, recovery, theme guides and technical references.',f"""
<div class="wrap library"><span class="label">LiteStep for Windows 11</span><h1>Documentation</h1>
<p class="lead">Guides for the development build and the v1 theme format.</p>
<label hidden id="filter">{icon('search')}<input type="search" aria-label="Search documentation" placeholder="Search guides and settings…" autocomplete="off"></label>
<p id="result" role="status"></p>
<div id="library">{catalog}</div><script type="application/json" id="terms">{json.dumps(index).replace('<','&lt;')}</script></div>""")
for slug,title,desc,section in [('index','LiteStep for Windows 11','Download LiteStep Beta 1 for Windows 11 x64, explore the SLATE desktop and build your first theme.','Overview'),('themes','Themes and downloads','Download the v1 theme kit and Harbor example, and try the SLATE button designs.','Themes')]:
    template=(root/f'{slug}.html').read_text(encoding='utf8')
    for key in arrows:
        template=template.replace('@'+key+'@',icon(key))
    emit(slug,title,desc,template,section)
