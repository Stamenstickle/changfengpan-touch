"""Build with an existing ESP-IDF installation, without changing machine settings."""
import argparse
import os
import re
from pathlib import Path
import subprocess
import sys

parser = argparse.ArgumentParser()
parser.add_argument('--idf', default=os.environ.get('IDF_PATH', 'E:/esp-idf-v5.5.3'))
parser.add_argument('--isolated', action='store_true', help='Generate configuration from tracked defaults in build/')
parser.add_argument('--project', type=Path, default=Path(__file__).resolve().parents[1], help='Project directory (also supports accessories/atom-lite)')
parser.add_argument('action', nargs='*', default=['build'])
args = parser.parse_args()
idf = Path(args.idf).resolve()
env = os.environ.copy()
env['IDF_PATH'] = str(idf)
version_text = (idf/'tools/cmake/version.cmake').read_text()
env['ESP_IDF_VERSION'] = '.'.join(re.findall(r'set\(IDF_VERSION_(?:MAJOR|MINOR|PATCH)\s+(\d+)\)', version_text))
tools = Path(env.get('IDF_TOOLS_PATH', str(Path.home()/'.espressif')))
py = tools/'python_env/idf5.5_py3.12_env/Scripts/python.exe'
if not py.exists(): py = Path(sys.executable)
env['IDF_PYTHON_ENV_PATH'] = str(py.parent.parent)
rom_dirs = sorted((tools/'tools/esp-rom-elfs').glob('*'))
if rom_dirs: env['ESP_ROM_ELF_DIR'] = str(rom_dirs[-1])
paths = [str(py.parent), str(idf/'tools')]
for pattern in ('tools/cmake/*/bin', 'tools/ninja/*', 'tools/xtensa-esp-elf/*/xtensa-esp-elf/bin',
                'tools/riscv32-esp-elf/*/riscv32-esp-elf/bin', 'tools/ccache/*'):
    paths += [str(p) for p in tools.glob(pattern) if p.is_dir()]
env['PATH'] = os.pathsep.join(paths+[env.get('PATH','')])
env['PYTHONIOENCODING'] = 'utf-8'
root = args.project.resolve()
options = ['-D', 'SDKCONFIG=build/sdkconfig.validation'] if args.isolated else []
raise SystemExit(subprocess.call([str(py), str(idf/'tools/idf.py'), *options, *args.action], cwd=root, env=env))
