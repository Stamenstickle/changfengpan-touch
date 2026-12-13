"""Host tests, fresh defaults-based S3 build and verified package. Does not access USB."""
from pathlib import Path
import subprocess
import sys
from package_firmware import source_hash
root=Path(__file__).resolve().parents[1]
subprocess.run([sys.executable,str(root/'tools/test_host.py'),*sys.argv[1:]],cwd=root,check=True)
config=root/'build/sdkconfig.validation'
config.unlink(missing_ok=True)
log=root/'build/validation-build.log'
with log.open('w',encoding='utf-8') as stream:
    source_before=source_hash()
    result=subprocess.run([sys.executable,str(root/'tools/build.py'),'--isolated','reconfigure','build'],cwd=root,stdout=stream,stderr=subprocess.STDOUT)
if result.returncode:
    print('BUILD FAILED:',log)
    print('\n'.join(log.read_text(encoding='utf-8',errors='replace').splitlines()[-35:]))
    raise SystemExit(result.returncode)
assert source_hash()==source_before, 'Sources/dependency lock changed during build; rerun validation before packaging'
print('BUILD PASSED:',log)
subprocess.run([sys.executable,str(root/'tools/package_firmware.py')],cwd=root,check=True)
