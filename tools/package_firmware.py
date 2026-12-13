"""Create/verify an S3 full image and content-addressed debugging bundle. Never flashes."""
import argparse
from datetime import datetime, timezone
import hashlib
import json
from pathlib import Path
import shutil
import subprocess

ROOT=Path(__file__).resolve().parents[1]
def sha(path): return hashlib.sha256(path.read_bytes()).hexdigest()
def source_hash():
    digest=hashlib.sha256()
    paths=[]
    for folder in ('main','components','tests','tools'):
        paths.extend(p for p in (ROOT/folder).rglob('*') if p.is_file() and '__pycache__' not in p.parts)
    paths.extend(p for p in (ROOT/'accessories').rglob('*')
                 if p.is_file() and not any(part in ('build','managed_components','__pycache__') for part in p.relative_to(ROOT/'accessories').parts)
                 and p.name not in ('sdkconfig','sdkconfig.old'))
    paths.extend(ROOT/f for f in ('sdkconfig.defaults','partitions.csv','CMakeLists.txt','dependencies.lock'))
    for p in sorted(paths): digest.update(p.relative_to(ROOT).as_posix().encode()+b'\0'+p.read_bytes())
    return digest.hexdigest()
def verify(directory):
    m=json.loads((directory/'manifest.json').read_text())
    for name,record in m['files'].items():
        p=directory/name
        assert p.stat().st_size==record['size'],name
        assert sha(p)==record['sha256'],name
    full=(directory/'full.bin').read_bytes()
    for offset,name in m['flash_files'].items():
        data=(directory/name).read_bytes(); start=int(offset,0)
        assert full[start:start+len(data)]==data, name
    for name in ('mahjong_brookesia.bin','bootloader.bin'):
        data=(directory/name).read_bytes()
        assert data[0]==0xE9 and int.from_bytes(data[12:14],'little')==9, 'Wrong chip image'
    assert full[3]>>4==4, 'Bootloader header must declare 16 MB'
    assert m['full_image_sha256']==sha(directory/'full.bin')
    print('VERIFIED',directory)
    return m
def package(python):
    build=ROOT/'build'
    config=(build/'sdkconfig.validation').read_text()
    for entry in ('CONFIG_IDF_TARGET="esp32s3"','CONFIG_ESPTOOLPY_FLASHSIZE_16MB=y','CONFIG_SPIRAM_MODE_OCT=y','CONFIG_SPIRAM=y',
                  'CONFIG_MBEDTLS_EXTERNAL_MEM_ALLOC=y','CONFIG_MBEDTLS_CERTIFICATE_BUNDLE=y'):
        assert entry in config,entry
    args=json.loads((build/'flasher_args.json').read_text())
    assert 'CONFIG_BSP_SD_FORMAT_ON_MOUNT_FAIL=y' not in config, 'Never auto-format user media'
    assert 'CONFIG_FATFS_LFN_HEAP=y' in config and 'CONFIG_FATFS_API_ENCODING_UTF_8=y' in config
    assert 'CONFIG_FREERTOS_TASK_CREATE_ALLOW_EXT_MEM=y' in config and 'CONFIG_SPIRAM_XIP_FROM_PSRAM=y' in config
    assert args['extra_esptool_args']['chip']=='esp32s3'
    assert (build/args['app']['file']).stat().st_size<0x400000
    full=build/'mahjong-brookesia-full.bin'
    cmd=[str(python),'-m','esptool','--chip','esp32s3','merge_bin','-o',str(full),*args['write_flash_args']]
    for offset,name in sorted(args['flash_files'].items(),key=lambda x:int(x[0],0)): cmd.extend([offset,str(build/name)])
    subprocess.run(cmd,check=True)
    full_sha=sha(full)
    current_source=source_hash()
    archive=build/'firmware'/full_sha
    if (archive/'manifest.json').exists():
        original=verify(archive)
        if original['source_sha256']==current_source:
            print('Reusing the first verified bundle:',archive)
            return archive
        # Companion/tool changes may leave the touchscreen image identical.
        # Keep the original bundle intact and bind this source tree separately.
        archive=build/'firmware'/(full_sha+'-'+current_source[:16])
        if (archive/'manifest.json').exists():
            existing=verify(archive)
            assert existing['source_sha256']==current_source
            print('Reusing the matching source bundle:',archive)
            return archive
    archive.mkdir(parents=True,exist_ok=True)
    flash_files={}
    items={full:'full.bin',build/'mahjong_brookesia.elf':'mahjong_brookesia.elf',build/'mahjong_brookesia.map':'mahjong_brookesia.map',
           build/'sdkconfig.validation':'sdkconfig',ROOT/'sdkconfig.defaults':'sdkconfig.defaults',ROOT/'dependencies.lock':'dependencies.lock',
           ROOT/'partitions.csv':'partitions.csv',build/'flasher_args.json':'flasher_args.json',build/'flash_args':'flash_args'}
    for offset,name in args['flash_files'].items():
        flat=Path(name).name; items[build/name]=flat;flash_files[offset]=flat
    # Each package binds ELF/MAP/source to this completed build, even if its image is identical.
    for source,name in items.items(): shutil.copy2(source,archive/name)
    manifest={'created_utc':datetime.now(timezone.utc).isoformat(),'project':'mahjong_brookesia','target':'esp32s3','idf':'5.5.3',
        'vendor_revision':'5157db7c888e476fd57f8a95020800377447478f','source_sha256':current_source,
        'full_image_sha256':full_sha,'flash_files':flash_files,'files':{name:{'sha256':sha(archive/name),'size':(archive/name).stat().st_size} for name in items.values()},
        'device_tested':False}
    (archive/'manifest.json').write_text(json.dumps(manifest,indent=2)+'\n',encoding='utf-8')
    verify(archive)
    print('FULL IMAGE SHA256',full_sha)
    print('ELF SHA256',manifest['files']['mahjong_brookesia.elf']['sha256'])
    return archive
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--verify',type=Path);p.add_argument('--python',type=Path,default=Path.home()/'.espressif/python_env/idf5.5_py3.12_env/Scripts/python.exe')
    a=p.parse_args()
    if a.verify: verify(a.verify.resolve())
    else: package(a.python)
