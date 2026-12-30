#!/usr/bin/env python3
import pathlib,sys,os,json,hashlib,re,subprocess,tempfile
here=pathlib.Path(__file__).resolve().parent;root=here/'openssl-source-supplement';rows=json.loads((here/'OPENSSL-SUPPLEMENT-FILES.json').read_text());proof=json.loads((root/'OPENSSL-SOURCE-PROVENANCE.json').read_text());assert proof['official_binary_package']['version']=='3.0.13-0ubuntu3.18' and proof['source_kit_sha256']==os.environ['SOURCE_KIT_SHA256']=='c1324be805c312d6bd623a8b79a264b99051d36eb67aa0ddda31b04523471a2b'
assert proof['source_files']['openssl_3.0.13.orig.tar.gz']['sha256']=='88525753f79d3bec27d2fa7c66aa0b92b3aa9498dafd93d7cfa4b3780cdae313'
commit=os.environ['GITHUB_SHA'];assert re.fullmatch('[a-f0-9]{40}',commit) and os.environ.get('GITHUB_REPOSITORY')=='TIZZ13/DeepTiz-Browser'
assert {x['name'] for x in rows}=={p.name for p in root.iterdir() if p.is_file()}
for row in rows:
 n=row['name'];assert pathlib.PurePosixPath(n).name==n and re.fullmatch('[a-zA-Z0-9_.-]+',n);b=(root/n).read_bytes();assert (hashlib.sha256(b).hexdigest(),len(b))==(row['sha256'],row['bytes']),n
 if n in proof['source_files']:assert row['sha256']==proof['source_files'][n]['sha256']
 url='https://raw.githubusercontent.com/TIZZ13/DeepTiz-Browser/'+commit+'/ci/fullformats/openssl-source-supplement/'+n
 with tempfile.TemporaryDirectory() as tmp:
  p=pathlib.Path(tmp)/n;subprocess.run(['curl','-fsSL','--connect-timeout','20','--retry','2','--max-time','90',url,'-o',str(p)],check=True);assert p.read_bytes()==b,n
print('PASS public immutable OpenSSL 3.18 source supplement at exact QA recipe commit, with matching previous-kit upstream original')
