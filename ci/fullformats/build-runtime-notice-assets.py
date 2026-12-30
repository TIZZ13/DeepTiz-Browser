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
# Static runtime license text bytes independently extracted from the exact published source kit and the pinned upstream archives. Verify the small immutable text payload, not a moving mirror response.
static=json.loads((here/'static-runtime-source-manifest.json').read_text());assert len(static)==6
names={'libfuse':['LICENSE','LGPL2.txt','GPL2.txt'],'squashfuse':['LICENSE'],'musl':['COPYRIGHT'],'zstd':['LICENSE','COPYING'],'zlib':['LICENSE'],'mimalloc2':['LICENSE'],'gcc-crt':['COPYING3','COPYING.RUNTIME']}
rows=json.loads((here/'STATIC-LICENSE-TEXTS-PROVENANCE.json').read_text());assert rows['source_kit_sha256']==os.environ['SOURCE_KIT_SHA256']=='c1324be805c312d6bd623a8b79a264b99051d36eb67aa0ddda31b04523471a2b'
expected={component+'/'+n for component,files in names.items() for n in files};assert {x['path'] for x in rows['files']}==expected and len(rows['files'])==len(expected)
source_rows={x['component']:x for x in static}
for row in rows['files']:
 component,n=row['path'].split('/');assert component in names and n in names[component]
 p=here/'verified-static-license-texts'/component/n;b=p.read_bytes();assert hashlib.sha256(b).hexdigest()==row['sha256'] and len(b)==row['bytes'],row['path']
 if component!='gcc-crt':assert row['source_archive_sha256']==source_rows[component]['sha256'] and row['source_archive_member']=='static-sources/'+source_rows[component]['filename']
 else:assert row['sha256']=={'COPYING3':'8ceb4b9ee5adedde47b31e975c1d90c73ad27b6b165a1dcd80c7c545eb65b903','COPYING.RUNTIME':'9d6b43ce4d8de0c878bf16b54d8e7a10d9bd42b75178153e3af6a815bdc90f74'}[n]
 d=out/'appimage-static-license-texts'/component;d.mkdir(parents=True,exist_ok=True);(d/n).write_bytes(b)
shutil.copy2(here/'STATIC-LICENSE-TEXTS-PROVENANCE.json',out/'STATIC-LICENSE-TEXTS-PROVENANCE.json')
shutil.copy2(here/'static-runtime-source-manifest.json',out/'static-runtime-source-manifest.json');shutil.copy2(here/'RUNTIME-SOURCE-REBUILD.md',out/'RUNTIME-SOURCE-REBUILD.md')
# Runtime source availability is an explicit release gate: this QA never asserts
# that the future source asset is already published; no binary artifact upload.
sha=os.environ.get('SOURCE_KIT_SHA256','');size=os.environ.get('SOURCE_KIT_BYTES','');assert re.fullmatch('[a-f0-9]{64}',sha) and size.isdigit() and int(size)<2_000_000_000
(out/'CORRESPONDING-SOURCE.txt').write_text('''DeepTiz Browser 1.2.12 — corresponding source for redistributed runtime components\nApplication GPL source: https://github.com/TIZZ13/DeepTiz-Browser/tree/2507244e170eefd868766b87dd39bf491380a8ab\nSeparate verified complete candidate third-party source companion: https://github.com/TIZZ13/DeepTiz-Browser/releases/download/v1.2.11/DeepTiz-Browser-1.2.11-third-party-sources.tar\nSHA256: '''+sha+'\nBytes: '+size+'''\nUse the bundled license texts, SDK SBOM, inventory and RUNTIME-SOURCE-REBUILD.md for exact corresponding source and independent library replacement/relink instructions. A distributor must maintain actual source availability and applicable redistribution rights. This QA build is NOT a public release; do not distribute its binaries before the exact source companion availability and legal inventory are confirmed.\n''')
# Exact corresponding source for the newer Ubuntu OpenSSL security package, with durable public recipe-commit links and full notices.
sslroot=here/'openssl-source-supplement';openssl=json.loads((sslroot/'OPENSSL-SOURCE-PROVENANCE.json').read_text());assert openssl['official_binary_package']['version']=='3.0.13-0ubuntu3.18';assert openssl['source_kit_sha256']==sha
commit=os.environ['GITHUB_SHA'];assert re.fullmatch('[a-f0-9]{40}',commit);base='https://raw.githubusercontent.com/TIZZ13/DeepTiz-Browser/'+commit+'/ci/fullformats/openssl-source-supplement/'
openssl['public_supplement_urls']={n:base+n for n in ['README.md','openssl_3.0.13-0ubuntu3.18.dsc','openssl_3.0.13-0ubuntu3.18.debian.tar.xz','openssl-copyright','OPENSSL-UPSTREAM-LICENSE.txt','OPENSSL-SOURCE-PROVENANCE.json']}
for n in ['openssl-copyright','OPENSSL-UPSTREAM-LICENSE.txt']:shutil.copy2(sslroot/n,out/n)
(out/'OPENSSL-SOURCE-PROVENANCE.json').write_text(json.dumps(openssl,indent=2)+'\n')
with (out/'CORRESPONDING-SOURCE.txt').open('a') as f:f.write('OpenSSL 3.18 security source supplement: '+base+'README.md\nThe exact matching upstream orig is in the above immutable source kit; exact signed Ubuntu 3.18 .dsc and Debian patch archive are available at the pinned public recipe commit. See OPENSSL-SOURCE-PROVENANCE.json and copyright/license files.\n')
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
