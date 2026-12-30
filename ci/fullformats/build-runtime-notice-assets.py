#!/usr/bin/env python3
"""Prepare runtime notice payload for evidence-only candidate, no app code edits.
Complete corresponding source is a separately approved release companion.
"""
import collections,hashlib,json,pathlib,re,shutil,subprocess,sys,tarfile,tempfile,os
here=pathlib.Path(__file__).resolve().parent;work=pathlib.Path(sys.argv[1]);qt=work/'qt';out=work/'notice-assets';out.mkdir(exist_ok=True)
# Prefer the owner-approved, verified compact source notice companion when published.
# The fallback independently regenerates from the official SHA-pinned source archives.
notice_zip=out/'QT-6.12.1-WebEngine-6.140.1-SOURCE-LICENSE-TEXTS.zip'
url=os.environ.get('SOURCE_NOTICE_URL','')
if url:
 assert url=='https://github.com/TIZZ13/DeepTiz-Browser/releases/download/v1.2.11/QT-6.12.1-WebEngine-6.140.1-SOURCE-LICENSE-TEXTS.zip'
 subprocess.run(['curl','-fsSL','--retry','2','--max-time','90',url,'-o',str(notice_zip)],check=True)
 assert hashlib.sha256(notice_zip.read_bytes()).hexdigest()=='62ffa2fac93b124e7bedff8a61fbb201c787b309a3d39fe779c7cca4bee46bfa'
 import zipfile
 with zipfile.ZipFile(notice_zip) as z:
  assert z.testzip() is None and len(z.namelist())==1876
  assert hashlib.sha256(z.read('qt-license-source-index.json')).hexdigest()=='661be610e898e3a0ee60f01301fc334f4b289d49c84321b8e5d5fa019efe5c88'
  for n in z.namelist():
   if n.startswith('licenses/by-sha256/'):assert hashlib.sha256(z.read(n)).hexdigest()==pathlib.PurePosixPath(n).name.split('.')[0]
else:
 subprocess.run([sys.executable,str(here/'build-qt-source-notice-zip.py'),str(here/'qt-corresponding-source-verified.json'),str(work/'notice-source-scratch'),str(notice_zip)],check=True)
 shutil.rmtree(work/'notice-source-scratch') # own empty temporary directory
# Actual official SDK Chromium SPDX full text, verified by reference accounting.
sb=qt/'sbom'/'qtwebengine-chromium-webengine-6.140.1.spdx.json';assert sb.is_file();r=json.loads(sb.read_bytes());e=r['hasExtractedLicensingInfos'];refs=set(re.findall(r'LicenseRef-[A-Za-z0-9._-]+','\n'.join(str(q.get('licenseConcluded',''))+' '+str(q.get('licenseDeclared','')) for q in r['packages'])));ids={q['licenseId'] for q in e};assert refs==ids and len(e)==135 and all(q.get('extractedText','').strip() for q in e) and all(q.get('licenseConcluded')!='NOASSERTION' for q in r['packages'])
assert len(r['packages'])==141 and hashlib.sha256(sb.read_bytes()).hexdigest()=='9fca992828152e75581265bac6b6cafcab50a7138c7cd1c70ded10321d2dd0ea'
m=collections.defaultdict(list)
for q in r['packages']:
 for ref in re.findall(r'LicenseRef-[A-Za-z0-9._-]+',str(q.get('licenseConcluded',''))+' '+str(q.get('licenseDeclared',''))):
  if q.get('name') not in m[ref]:m[ref].append(q.get('name'))
notice=out/'LINUX-CHROMIUM-SBOM-NOTICES.txt'
with notice.open('w',newline='\n') as f:
 f.write('Qt SDK Linux QtWebEngine 6.140.1 — exact vendor Chromium SPDX extracted license texts\nSource SPDX SHA256 '+hashlib.sha256(sb.read_bytes()).hexdigest()+'\n141 package records; 135 extracted licenses, 135 references resolved. Source: official SHA-pinned Linux SDK archive, not guessed from Windows. This is source/license evidence, not a legal warranty.\n\n')
 for q in e:f.write('='*80+'\n'+q['licenseId']+'\nComponents: '+', '.join(m[q['licenseId']])+'\n'+q['extractedText']+'\n\n')
assert hashlib.sha256(notice.read_bytes()).hexdigest()=='ae685fc4dc2d64584f3fa742363b3840e1ef9a0ad738714b5c645aa776534009'
# All static runtime components' exact license texts from the already pinned upstream source archives.
static=json.loads((here/'static-runtime-source-manifest.json').read_text());assert len(static)==6
names={'libfuse':['LICENSE','LGPL2.txt','GPL2.txt'],'squashfuse':['LICENSE'],'musl':['COPYRIGHT'],'zstd':['LICENSE','COPYING'],'zlib':['LICENSE'],'mimalloc2':['LICENSE']}
for row in static:
 name=row['component'];d=out/'appimage-static-license-texts'/name;d.mkdir(parents=True,exist_ok=True)
 with tempfile.TemporaryDirectory(prefix='runtime-license-',dir=work) as tmp:
  p=pathlib.Path(tmp)/row['filename'];subprocess.run(['curl','-fsSL','--retry','2','--max-time','90',row['url'],'-o',str(p)],check=True);b=p.read_bytes();assert hashlib.sha256(b).hexdigest()==row['sha256'] and len(b)==row['bytes']
  with tarfile.open(p) as t:
   for n in names[name]:
    a=[x for x in t.getmembers() if x.isreg() and pathlib.PurePosixPath(x.name).name==n and len(pathlib.PurePosixPath(x.name).parts)==2];assert len(a)==1,(name,n);(d/n).write_bytes(t.extractfile(a[0]).read())
# GCC CRT terms: exact upstream runtime exception / GPLv3 texts, not a licensing assertion.
for name,h in [('COPYING3','8ceb4b9ee5adedde47b31e975c1d90c73ad27b6b165a1dcd80c7c545eb65b903'),('COPYING.RUNTIME','9d6b43ce4d8de0c878bf16b54d8e7a10d9bd42b75178153e3af6a815bdc90f74')]:
 d=out/'appimage-static-license-texts'/'gcc-crt';d.mkdir(parents=True,exist_ok=True);p=d/name;subprocess.run(['curl','-fsSL','--retry','2','--max-time','30',f'https://raw.githubusercontent.com/gcc-mirror/gcc/releases/gcc-14.2.0/{name}','-o',str(p)],check=True);assert hashlib.sha256(p.read_bytes()).hexdigest()==h
shutil.copy2(here/'static-runtime-source-manifest.json',out/'static-runtime-source-manifest.json');shutil.copy2(here/'RUNTIME-SOURCE-REBUILD.md',out/'RUNTIME-SOURCE-REBUILD.md')
# Runtime source availability is an explicit release gate: this QA never asserts
# that the future source asset is already published; no binary artifact upload.
sha=os.environ.get('SOURCE_KIT_SHA256','');size=os.environ.get('SOURCE_KIT_BYTES','');assert re.fullmatch('[a-f0-9]{64}',sha) and size.isdigit() and int(size)<2_000_000_000
(out/'CORRESPONDING-SOURCE.txt').write_text('''DeepTiz Browser 1.2.11 — corresponding source for redistributed runtime components\nApplication GPL source: https://github.com/TIZZ13/DeepTiz-Browser/tree/e76209ed5697dc54827eed152394c765f1a83adc\nSeparate verified complete candidate third-party source companion: https://github.com/TIZZ13/DeepTiz-Browser/releases/download/v1.2.11/DeepTiz-Browser-1.2.11-third-party-sources.tar\nSHA256: '''+sha+'\nBytes: '+size+'''\nUse the bundled license texts, SDK SBOM, inventory and RUNTIME-SOURCE-REBUILD.md for exact corresponding source and independent library replacement/relink instructions. A distributor must maintain actual source availability and applicable redistribution rights. This QA build is NOT a public release; do not distribute its binaries before the exact source companion availability and legal inventory are confirmed.\n''')
# Feature gate from actual SDK header, not just nominal version.
flags=[]
for p in qt.joinpath('include').rglob('*config_p.h'):
 try:s=p.read_text()
 except UnicodeError:continue
 for line in s.splitlines():
  if line.startswith('#define QT_FEATURE_webengine_') and any(w in line.lower() for w in ('proprietary','pipewire','kerberos','webrtc')):flags.append(line)
assert any(re.fullmatch(r'#define QT_FEATURE_webengine_proprietary_codecs\s+-1',l.strip()) for l in flags),flags
(work/'evidence'/'actual-webengine-feature-flags.txt').write_text('\n'.join(sorted(set(flags)))+'\n')
print('PASS runtime notice source zip, actual Chromium SPDX, static license texts and codec-feature gate. Source availability/rights still separate release prerequisite.')
