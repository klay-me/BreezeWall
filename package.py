from pathlib import Path
import zipfile
source=Path('dist/BreezeWall-Source.zip')
with zipfile.ZipFile(source,'w',compression=zipfile.ZIP_DEFLATED) as z:
 for p in ['src','docs','bootstrap.sh','README.md','PERFORMANCE.md','verify.py','package.py','build.sh','build.ps1','check.sh','build-ffmpeg.sh','curl-options.cmake','build/ffmpeg-8.1.4.tar.xz','build/nettools/curl-8.24.0.tar.xz']:
  path=Path(p)
  if not path.exists(): raise FileNotFoundError(path)
  for f in sorted(path.rglob('*')) if path.is_dir() else [path]:
   if f.is_file():z.write(f,arcname=f.as_posix())
zipname=Path('BreezeWall-Win11-x64.zip')
with zipfile.ZipFile(zipname,'w',compression=zipfile.ZIP_DEFLATED) as z:
 for f in sorted(Path('dist').rglob('*')):
  if f.is_file():z.write(f,f.relative_to('dist').as_posix())
for f in (source,zipname):
 with zipfile.ZipFile(f) as z:
  assert z.testzip() is None
  print(f,len(z.namelist()),f.stat().st_size)
