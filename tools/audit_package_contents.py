#!/usr/bin/env python3
"""LD-07: fail if a package tree contains ROM/BIOS/WAD/cover content."""
import pathlib,sys
BAD={'.wbfs','.iso','.gcm','.ciso','.bin','.cue','.chd','.sfc','.smc','.nes','.gba','.gb','.gbc','.wad','.bios'}
def audit(root):
 bad=[]
 for p in pathlib.Path(root).rglob('*'):
  if p.is_file() and p.suffix.lower() in BAD: bad.append(str(p))
  if p.is_file() and p.name.lower() in ('scph1001.bin','bios.bin','gba_bios.bin'): bad.append(str(p))
 return bad
if __name__=='__main__':
 bad=audit(sys.argv[1] if len(sys.argv)>1 else '.')
 print('\n'.join(bad) if bad else 'OK: nenhum conteudo protegido')
 raise SystemExit(1 if bad else 0)
