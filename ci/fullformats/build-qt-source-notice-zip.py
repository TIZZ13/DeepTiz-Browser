#!/usr/bin/env python3
"""Rebuild the exact shared Qt source notice kit from official SHA-pinned source archives.
Intended for disposable packaging CI; no browser application source changes.
Usage: python build-qt-source-notice-zip.py <manifest.json> <new scratch dir> <new output.zip>
"""
import collections,hashlib,json,pathlib,re,shutil,subprocess,sys,tarfile,zipfile
mf,scratch,output=map(pathlib.Path,sys.argv[1:]);scratch.mkdir(parents=True,exist_ok=False);assert not output.exists();rows=json.loads(mf.read_bytes());assert len(rows)==10 and sum(r['actual_bytes'] for r in rows)==690814304
index=[];skipped=[];byarchive={};texts={}
lic_name=re.compile(r'^(?:license(?:[._-].*)?|copying(?:[._-].*)?|copyright(?:[._-].*)?|third[_-]?party[_-]?notices(?:[._-].*)?|notice(?:[._-].*)?|authors(?:[._-].*)?|(?:lgpl|gpl)[0-9._-]*(?:\.txt)?|readme\.chromium|qt_attributions?\.json|reuse\.toml|credits\.html)$',re.I)
for r in rows:
 n=r['filename'];u=r['url'];assert pathlib.Path(n).name==n and u.startswith('https://download.qt.io/official_releases/')
 p=scratch/n;subprocess.run(['curl','-fsSL','--retry','2','--max-time','600',u,'-o',str(p)],check=True)
 h=hashlib.sha256()
 with p.open('rb') as f:
  for b in iter(lambda:f.read(1024*1024),b''):h.update(b)
 assert h.hexdigest()==r['official_sha256'] and p.stat().st_size==r['actual_bytes'],n
 count=0;total=0;kwargs={'stream':True} if sys.version_info>=(3,13) else {}
 with tarfile.open(p,mode='r|xz',**kwargs) as tar:
  for m in tar:
   # In Python <3.13 clear member cache for bounded memory in sequential mode.
   # Only regular file bodies are read; no symlink resolution or extraction.
   if sys.version_info<(3,13):tar.members.clear()
   if not m.isreg():continue
   q=pathlib.PurePosixPath(m.name);nm=q.name
   include=(lic_name.fullmatch(nm) is not None or any(x=='LICENSES' for x in q.parts) or nm=='dep5' and '.reuse' in q.parts)
   if not include:continue
   if m.size>16*1024*1024:skipped.append({'archive':n,'path':m.name,'bytes':m.size,'reason':'large; exact source retained'});continue
   f=tar.extractfile(m);assert f is not None;data=f.read();assert len(data)==m.size
   h=hashlib.sha256(data).hexdigest();texts.setdefault(h,data);index.append({'archive':n,'path':m.name,'sha256':h,'bytes':len(data)});count+=1;total+=len(data)
 byarchive[n]={'selected_texts':count,'selected_logical_bytes':total};print('Verified source, scanned exact license texts',n,count,flush=True)
 p.unlink()
idx=(json.dumps({'coverage':'source license/attribution metadata and notices matching selected source paths only; actual linked/non-ELF inventory and generated credits separate review','archives':byarchive,'files':index,'skipped':skipped},indent=2)+'\n').encode()
assert len(index)==3003 and len(texts)==1873 and not skipped
assert hashlib.sha256(idx).hexdigest()=='661be610e898e3a0ee60f01301fc334f4b289d49c84321b8e5d5fa019efe5c88','source-license index mismatch'
verified=(json.dumps(rows,indent=2)+'\n').encode();assert hashlib.sha256(verified).hexdigest()=='4d2fea9c8e2254e7b5abbdc49649b1de3ab7b694ffd22343791f0a09d5766538'
readme=b'''DeepTiz 1.2.11 candidate: exact official Qt source license and attribution texts (not a final package clearance).\nAll source archives have been downloaded once from official Qt and SHA-256 verified.\nThis ZIP deduplicates selected source license/attribution documents byte-for-byte; each exact original archive path maps to a SHA-256 document identifier in qt-license-source-index.json. Source text coverage is broader than a runtime-only inventory and does not prove which third-party code was linked, nor replace actual runtime inventory, generated Chromium notices, or the full corresponding source archive access/relink rights.\nFiles are not edited. Plain text may include notices from code not shipped. Refer to actual component versions, distribution rights, separately hosted verified source and rebuild instructions after release review.\n'''
with zipfile.ZipFile(output,'w',compression=zipfile.ZIP_DEFLATED,compresslevel=6) as z:
 def add(path,bytes_):
  i=zipfile.ZipInfo(path,(2026,12,30,7,0,0));i.compress_type=zipfile.ZIP_DEFLATED;i.external_attr=0o644<<16;z.writestr(i,bytes_,compress_type=zipfile.ZIP_DEFLATED,compresslevel=6)
 add('README.txt',readme);add('qt-license-source-index.json',idx);add('qt-corresponding-source-verified.json',verified)
 for h,data in sorted(texts.items()):
  try:data.decode('utf-8');ext='.txt'
  except UnicodeDecodeError:ext='.original'
  add('licenses/by-sha256/'+h+ext,data)
with zipfile.ZipFile(output) as z:
 assert z.testzip() is None and len(z.namelist())==1876
 for n in z.namelist():
  if n.startswith('licenses/by-sha256/'):assert hashlib.sha256(z.read(n)).hexdigest()==pathlib.PurePosixPath(n).name.split('.')[0]
print('PASS exact source notice ZIP internal SHA256 manifest. Outer hash depends on compressor version:',hashlib.sha256(output.read_bytes()).hexdigest(),output.stat().st_size)
