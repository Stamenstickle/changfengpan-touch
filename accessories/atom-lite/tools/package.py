"""Archive the completed Atom ESP32 build; does not flash hardware."""
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import sys

ROOT=Path(__file__).resolve().parents[1]
def sha(p): return hashlib.sha256(p.read_bytes()).hexdigest()
def verify(folder):
    m=json.loads((folder/'manifest.json').read_text(encoding='utf-8'))
    for name,entry in m['files'].items():
        assert sha(folder/name)==entry['sha256'] and (folder/name).stat().st_size==entry['size'], name
    full=(folder/'full.bin').read_bytes()
    for offset,name in m['flash_files'].items():
        data=(folder/name).read_bytes();at=int(offset,0)
        assert full[at:at+len(data)]==data,name
    for name in ('bootloader.bin','atom_riichi.bin'):
        data=(folder/name).read_bytes()
        assert data[0]==0xe9 and int.from_bytes(data[12:14],'little')==0,'Not an ESP32 image'
    assert m['full_sha256']==sha(folder/'full.bin')
    print('VERIFIED',folder)
    return m
def package():
    b=ROOT/'build';args=json.loads((b/'flasher_args.json').read_text())
    assert args['extra_esptool_args']['chip']=='esp32'
    config=(b/'sdkconfig.validation').read_text()
    assert 'CONFIG_IDF_TARGET="esp32"' in config and 'CONFIG_ESPTOOLPY_FLASHSIZE_4MB=y' in config
    full=b/'atom-riichi-full.bin'
    command=[sys.executable,'-m','esptool','--chip','esp32','merge_bin','-o',str(full),*args['write_flash_args']]
    for offset,name in args['flash_files'].items():command.extend([offset,str(b/name)])
    subprocess.run(command,check=True)
    folder=b/'firmware'/sha(full);folder.mkdir(parents=True,exist_ok=True)
    if (folder/'manifest.json').exists():verify(folder);return
    sources={full:'full.bin',b/'atom_riichi.elf':'atom_riichi.elf',b/'atom_riichi.map':'atom_riichi.map',
             b/'sdkconfig.validation':'sdkconfig',b/'flasher_args.json':'flasher_args.json',b/'flash_args':'flash_args'}
    flash={}
    for offset,name in args['flash_files'].items():
        flat=Path(name).name;sources[b/name]=flat;flash[offset]=flat
    for source,name in sources.items():shutil.copy2(source,folder/name)
    inputs=sorted(p for p in (ROOT/'main').rglob('*') if p.is_file())
    inputs += [ROOT/'CMakeLists.txt',ROOT/'sdkconfig.defaults']
    shared=ROOT.parents[1]/'components/riichi_radio'
    inputs += sorted(p for p in shared.rglob('*') if p.is_file())
    digest=hashlib.sha256()
    for p in inputs:digest.update(p.relative_to(ROOT.parents[1]).as_posix().encode()+b'\0'+p.read_bytes())
    m={'target':'esp32','idf':'5.5.3','full_sha256':sha(full),'source_sha256':digest.hexdigest(),
       'flash_files':flash,'device_tested':False,'files':{
           name:{'sha256':sha(folder/name),'size':(folder/name).stat().st_size} for name in sources.values()}}
    (folder/'manifest.json').write_text(json.dumps(m,indent=2)+'\n',encoding='utf-8');verify(folder)
    print('FULL IMAGE SHA256',m['full_sha256'])
if __name__=='__main__':
    if len(sys.argv)==3 and sys.argv[1]=='--verify':verify(Path(sys.argv[2]))
    else:package()
