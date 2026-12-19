from pathlib import Path
import subprocess as sp,re,hashlib,zipfile
p=Path('dist/BreezeWall')
dlls={f.name.lower():f for f in p.glob('*.dll')}
def dump(cmd,f):
 out=sp.check_output(['build/toolchain/bin/llvm-readobj',cmd,f],text=True)
 assert 'Arch: x86_64' in out
 return out
exports={n:set(re.findall(r'  Name: (.+)',dump('--coff-exports',f))) for n,f in dlls.items()}
for f in [p/'BreezeWall.exe',*dlls.values()]:
 out=dump('--coff-imports',f)
 count=0
 for block in re.findall(r'Import \{(.*?)\}',out,re.S):
  n=re.search('Name: (.*)',block).group(1).lower()
  if n in exports:
   syms=set(re.findall(r'Symbol: (\S+)',block))
   assert not syms-exports[n],(f,n,syms-exports[n])
   count+=len(syms)
  else:
   assert n.startswith('api-ms-win-') or n in 'kernel32.dll bcrypt.dll gdi32.dll shell32.dll user32.dll ole32.dll comdlg32.dll wtsapi32.dll dwmapi.dll gdiplus.dll advapi32.dll winhttp.dll shlwapi.dll crypt32.dll secur32.dll ws2_32.dll iphlpapi.dll'.split(),n
 print(f.name,'x64 OK, matched',count,'external symbols in bundled libraries')
assert len(dlls)==4
with (p/'SHA256.txt').open('w',encoding='utf-8-sig') as mf:
 for f in sorted(p.rglob('*')):
  if f.is_file() and f.name!='SHA256.txt':
   mf.write(hashlib.sha256(f.read_bytes()).hexdigest()+'  '+f.relative_to(p).as_posix()+'\r\n')
print('Package size',sum(f.stat().st_size for f in p.rglob('*') if f.is_file()))
