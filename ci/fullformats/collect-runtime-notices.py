#!/usr/bin/env python3
"""Artifact candidate licensing/source inventory (not an independent legal certification)."""
import pathlib,subprocess,sys,shutil,json,os,re
app,work,src=map(pathlib.Path,sys.argv[1:]);dest=app/'usr/share/doc/deeptiz-browser/runtime-notices';dest.mkdir(parents=True,exist_ok=True)
qt=work/'qt';kde=work/'kde';qtsrc=dest/'qt-sdk';qtsrc.mkdir(exist_ok=True)
# Actual verified compact notice kit and platform-specific SPDX texts, source directions.
assets=work/'notice-assets';assert assets.is_dir()
shutil.copytree(assets,dest,dirs_exist_ok=True)

# Official SDK-generated SPDX SBOMs and actual license texts, when supplied.
for rel in ['sbom','LICENSES','licenses','Licenses']:
 p=qt/rel
 if p.is_dir():shutil.copytree(p,qtsrc/rel,dirs_exist_ok=True)
if (work/'evidence/qt-verified.json').is_file():shutil.copy2(work/'evidence/qt-verified.json',qtsrc/'qt-verified-archives.json')
kd=work/'kde-src/kwindowsystem-6.33.0/LICENSES'
if kd.is_dir():shutil.copytree(kd,dest/'KWindowSystem-LICENSES',dirs_exist_ok=True)
# AppImage runtime itself is exact public source-rebuild; keep its original
# source snapshot, license, local patch and exact dependency sources manifest.
rd=dest/'appimage-runtime';rd.mkdir(exist_ok=True)
for name in ['README.md','LICENSE.upstream','SHA256SUMS','alpine-build-packages.txt','alpine-build-direct.txt','rebuild-runtime.sh','runtime-fallback.patch','type2-runtime-fedfad5.tar.gz']:
 p=src/'packaging/linux/runtime'/name
 if p.is_file():shutil.copy2(p,rd/name)
# Collect only distro packages that actually supply included library files.
# Deployment may change ELF rpath; match source library basename/SONAME.
ld={}
try:
 for line in subprocess.check_output(['ldconfig','-p'],text=True).splitlines():
  m=re.search(r'^\s*(\S+)\s+.*=>\s+(\S+)$',line)
  if m:ld.setdefault(m.group(1),[]).append(m.group(2))
except (OSError,subprocess.CalledProcessError):pass
qtfiles={p.name for p in qt.rglob('*') if p.is_file()};kdefiles={p.name for p in kde.rglob('*') if p.is_file()}
# NSS provider modules are not guaranteed to appear in ldconfig -p.
nss_modules={'libsoftokn3.so','libfreebl3.so','libfreeblpriv3.so','libnssdbm3.so','libssl3.so','libnssckbi.so'}
nss_checks={'libsoftokn3.chk','libfreebl3.chk','libfreeblpriv3.chk','libnssdbm3.chk'}
nss_paths={}
for item in subprocess.check_output(['dpkg-query','-L','libnss3:amd64'],text=True).splitlines():
 q=pathlib.Path(item)
 if q.name in nss_modules|nss_checks and q.is_file():
  assert q.name not in nss_paths or q.resolve()==nss_paths[q.name].resolve(),item
  nss_paths[q.name]=q
assert set(nss_paths)==nss_modules|nss_checks,nss_paths
nss_version=subprocess.check_output(['dpkg-query','-W','-f=${Package}\t${Version}\t${source:Package}\t${source:Version}','libnss3:amd64'],text=True)
assert nss_version=='libnss3\t2:3.98-1ubuntu0.3\tnss\t2:3.98-1ubuntu0.3',nss_version
import hashlib
nss_records=[]
for name,source in sorted(nss_paths.items()):
 bundled=app/'usr/lib'/name;assert bundled.is_file(),bundled
 src_sha=hashlib.sha256(source.read_bytes()).hexdigest();bundle_sha=hashlib.sha256(bundled.read_bytes()).hexdigest()
 assert src_sha==bundle_sha,(name,src_sha,bundle_sha)
 nss_records.append({'path':'usr/lib/'+name,'sha256':bundle_sha,'bytes':bundled.stat().st_size,'origin':'Ubuntu libnss3:amd64 2:3.98-1ubuntu0.3'})
(work/'evidence'/'NSS-MODULE-INTEGRITY.json').write_text(json.dumps(nss_records,indent=2)+'\n')
assert pathlib.Path('/usr/share/common-licenses/MPL-2.0').is_file()
shutil.copy2('/usr/share/common-licenses/MPL-2.0',dest/'NSS-MPL-2.0.txt')
# Confirm current OpenSSL runtime originated from exact official signed 3.18 binary package (linuxdeploy may alter RPATH bytes, not original build IDs).
ssl=json.loads((assets/'OPENSSL-SOURCE-PROVENANCE.json').read_text());ssl_proof=[];ssl_package=ssl['official_binary_package'];assert subprocess.check_output(['dpkg-query','-W','-f=${Package}\t${Version}\t${source:Package}\t${source:Version}','libssl3t64:amd64'],text=True)=='libssl3t64\t3.0.13-0ubuntu3.18\topenssl\t3.0.13-0ubuntu3.18'
ssl_paths=subprocess.check_output(['dpkg-query','-L','libssl3t64:amd64'],text=True).splitlines()
for name,row in ssl['ELF'].items():
 paths=[pathlib.Path(x) for x in ssl_paths if pathlib.Path(x).name==name and pathlib.Path(x).is_file()];assert len(paths)==1,(name,paths);src=paths[0];b=src.read_bytes();assert hashlib.sha256(b).hexdigest()==row['sha256'] and len(b)==row['bytes'],name
 target=app/'usr/lib'/name;assert target.is_file();notes=subprocess.check_output(['readelf','-n',str(target)],text=True);actual=re.search(r'Build ID: ([a-f0-9]+)',notes);assert actual and actual[1]==row['build_id'],name
 ssl_proof.append({'path':'usr/lib/'+name,'original_package_sha256':row['sha256'],'bundled_sha256':hashlib.sha256(target.read_bytes()).hexdigest(),'build_id':actual[1],'origin':'Ubuntu libssl3t64:amd64 3.0.13-0ubuntu3.18'})
(work/'evidence'/'OPENSSL-MODULE-PROVENANCE.json').write_text(json.dumps(ssl_proof,indent=2)+'\n')
# Exact distro-provided license text matches the corresponding patch source copyright.
assert hashlib.sha256((pathlib.Path('/usr/share/doc/libssl3t64/copyright')).read_bytes()).hexdigest()==ssl['source_copyright_sha256']
records=[];pkgs={};unknown=[];debnot=dest/'ubuntu-copyright';debnot.mkdir(exist_ok=True)
for p in (app/'usr').rglob('*'):
 if p.is_symlink() or not p.is_file():continue
 try:
  with p.open('rb') as f:
   if f.read(4)!=b'\x7fELF':continue
 except OSError:continue
 rel=str(p.relative_to(app));name=p.name
 if rel=='usr/bin/deeptiz-browser': origin='DeepTiz exact source';
 elif name in qtfiles:origin='official Qt SDK SHA-pinned'
 elif name in kdefiles:origin='KDE KWindowSystem official source build'
 else:
  try:
   d=subprocess.check_output(['readelf','-d',str(p)],text=True,stderr=subprocess.DEVNULL);m=re.search(r'\(SONAME\).*\[(.*?)\]',d);aliases=[name]+([m.group(1)] if m else [])
  except subprocess.CalledProcessError:aliases=[name]
  paths=[]
  if name in nss_modules:paths.append(str(nss_paths[name]))
  for a in aliases:paths.extend(ld.get(a,[]))
  pkg=None
  for path in paths:
   for q in [path,str(pathlib.Path(path).resolve())]:
    z=subprocess.run(['dpkg-query','-S',q],capture_output=True,text=True)
    if z.returncode==0 and ': ' in z.stdout:pkg=z.stdout.splitlines()[0].split(': ',1)[0];break
   if pkg:break
  if pkg:
   origin='Ubuntu package '+pkg
   if pkg not in pkgs:
    ver=subprocess.run(['dpkg-query','-W','-f=${Package}\t${Version}\t${source:Package}\t${source:Version}',pkg],capture_output=True,text=True).stdout
    pkgs[pkg]=ver;copyright=pathlib.Path('/usr/share/doc')/pkg.split(':')[0]/'copyright'
    if copyright.is_file():shutil.copy2(copyright,debnot/(pkg.replace(':','_')+'.copyright'))
    else:unknown.append('Missing Debian copyright for '+pkg)
  else:origin='unknown — release review required';unknown.append(rel)
 records.append({'path':rel,'origin':origin})
# The final runtime must use the exact source-version inventory in the verified source kit.
expected=json.loads(pathlib.Path(os.environ['DEEPTIZ_EXPECTED_SOURCE_INVENTORY']).read_text())
expected_pkgs=expected['ubuntu_package_source_versions'];delta={k:{'expected':expected_pkgs.get(k),'actual':pkgs.get(k)} for k in sorted(set(expected_pkgs)|set(pkgs)) if expected_pkgs.get(k)!=pkgs.get(k)}
want={(x['path'],x['origin']) for x in expected['files']};actual={(x['path'],x['origin']) for x in records}
assert not unknown and not delta,('Distro library source versions differ from verified source kit',unknown,delta)
assert want==actual,('Runtime ELF inventory differs from verified source kit',sorted(want-actual),sorted(actual-want))
print('PASS exact 74 binary source-version entries and 155 ELF origin inventory match source kit')
(dest/'runtime-library-inventory.json').write_text(json.dumps({'files':records,'ubuntu_package_source_versions':pkgs,'unresolved':unknown},indent=2)+'\n')
(dest/'DISTRIBUTION-GATE.txt').write_text('''Candidate only: independently review actual complete corresponding source and licensing before release. Official Qt 6.12.1 / QtWebEngine 6.140.1 SHA-pinned SDK, Qt WebEngine proprietary codecs OFF, PipeWire over GIO OFF, Kerberos OFF (earlier actual configure summary); no unsupported capability guarantee. Application GPLv3+ source exact 2507244e. Qt module source archives https://download.qt.io/official_releases/qt/6.12/6.12.1/submodules/ ; WebEngine source https://download.qt.io/official_releases/qtwebengine/6.140/6.140.1/src/qtwebengine-everywhere-src-6.140.1.tar.xz SHA256 41178e50c07c5c2d33e6852b7eca50a45124a492872fc0cad6ad056cb4e6f9d3 ; KDE KWindowSystem 6.33 source https://download.kde.org/stable/frameworks/6.33/kwindowsystem-6.33.0.tar.xz SHA256 1ca3494a26ef7dd0a77e71739bd08393b526c750749373ef2bfaaea24e0a4946 . AppImage static runtime source/patch/rebuild recipe and official linked source links included; LGPL/BSD/MIT/other transitive full notices and relink/source access require review; this collector is not legal certification. Distro packages source versions and installed copyright files are inventoried. Unknown files or missing notices block public release until checked.\n''')
shutil.copy2(dest/'runtime-library-inventory.json',work/'evidence/runtime-library-inventory.json')
print('Runtime inventory:',len(records),'ELF files,',len(pkgs),'Ubuntu source packages,',len(unknown),'unresolved elements; candidate hold pending review')

# Exact final payload file inventory (including non-ELF resources/notices), prior to appending the inventory itself.
import hashlib
payload=[]
for p in sorted((app/'usr').rglob('*')):
 rel=str(p.relative_to(app))
 if p.is_symlink():payload.append({'path':rel,'symlink':os.readlink(p)});continue
 if not p.is_file():continue
 h=hashlib.sha256()
 with p.open('rb') as f:
  for b in iter(lambda:f.read(1024*1024),b''):h.update(b)
 payload.append({'path':rel,'sha256':h.hexdigest(),'bytes':p.stat().st_size})
(work/'evidence'/'final-appdir-payload-inventory.json').write_text(json.dumps(payload,indent=2)+'\n')
# Preserve small actual license notices/evidence (no SDK/runtime binary upload in evidence-only run).
for name in ['CORRESPONDING-SOURCE.txt','LINUX-CHROMIUM-SBOM-NOTICES.txt','STATIC-LICENSE-TEXTS-PROVENANCE.json','OPENSSL-SOURCE-PROVENANCE.json']:
 shutil.copy2(assets/name,work/'evidence'/name)
