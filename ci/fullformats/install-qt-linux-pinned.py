#!/usr/bin/env python3
import hashlib,json,pathlib,subprocess,sys,tempfile
manifest,prefix,report=map(pathlib.Path,sys.argv[1:]); rows=json.loads(manifest.read_text());prefix.mkdir(parents=True,exist_ok=True)
assert len(rows)==11
with tempfile.TemporaryDirectory(prefix='dt-qt-pinned-') as tmp:
 for row in rows:
  url=row['url'];name=row['archive'];p=pathlib.Path(tmp)/name
  assert url.startswith('https://download.qt.io/online/qtsdkrepository/linux_x64/') and p.parent==pathlib.Path(tmp)
  subprocess.run(['curl','-fsSL','--retry','3','--connect-timeout','20','--max-time','360',url,'-o',str(p)],check=True)
  h=hashlib.sha256();
  with p.open('rb') as f:
   for b in iter(lambda:f.read(1024*1024),b''): h.update(b)
  assert h.hexdigest()==row['sha256'] and p.stat().st_size==row['bytes'],name
  # Qt's separate ICU archive stores bare libicu*.so files at archive root.
  destination=prefix/'lib' if name.startswith('icu-linux-') else prefix
  destination.mkdir(parents=True,exist_ok=True)
  subprocess.run(['7z','x','-y',f'-o{destination}',str(p)],check=True,stdout=subprocess.DEVNULL)
  p.unlink();print('Verified and extracted',name,flush=True)
report.write_text(json.dumps(rows,indent=2)+'\n')
