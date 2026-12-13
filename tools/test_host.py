"""Run the original settlement/parser regressions and transaction tests."""
from pathlib import Path
import argparse
import shutil
import subprocess
import os

p = argparse.ArgumentParser()
p.add_argument('--cc', default=shutil.which('cc') or shutil.which('gcc') or '.tools/tcc/tcc.exe')
a = p.parse_args()
root = Path(__file__).resolve().parents[1]
cc = Path(a.cc)
if not cc.is_absolute() and (root/cc).exists(): cc = root/cc
out = root/'build/host-tests'
out.mkdir(parents=True, exist_ok=True)
radio=root/'components/riichi_radio'
exe=out/'test_radio.exe'
subprocess.run([str(cc),'-Wall','-Werror','-I'+str(radio/'include'),
                str(radio/'riichi_radio.c'),str(root/'tests/wireless/test_radio.c'),'-o',str(exe)],check=True)
subprocess.run([str(exe)],check=True)
print('PASS wireless protocol and reed debounce')
core = root/'components/mahjong_core'
for test in sorted((root/'tests').glob('test_*.c')):
    exe = out/(test.stem+'.exe')
    subprocess.run([str(cc), '-Wall', '-Werror', '-I'+str(core/'include'), *map(str,core.glob('*.c')), str(test), '-o', str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
    print('PASS', test.name)

# Compile the actual locally overridden SDK bridge, not a parallel implementation.
sdk = root/'components/esp_xiaozhi'
idf = Path(os.environ.get('IDF_PATH', 'E:/esp-idf-v5.5.3'))
json = idf/'components/json/cJSON'
exe = out/'test_mcp_bridge.exe'
subprocess.run([str(cc), '-Wall', '-I'+str(root/'tests/xiaozhi/stubs'),
                '-I'+str(sdk/'src/priv_include'), '-I'+str(json),
                str(sdk/'src/esp_xiaozhi_mcp.c'), str(json/'cJSON.c'),
                str(root/'tests/xiaozhi/test_mcp_bridge.c'), '-o',str(exe)],check=True)
subprocess.run([str(exe)],check=True)

# Execute the actual SDK argument dispatcher, which previously rejected inputs
# the same SDK advertised as optional. Only its OS/list storage is stubbed.
mcp = root/'components/mcp-c-sdk'
# TCC on Windows does not reliably identify #pragma-once headers reached via
# different include paths. Add conventional guards to exact host-only copies.
for header in ('include/esp_mcp_property.h','include/esp_mcp_data.h','src/priv_include/esp_mcp_property_priv.h'):
    path=mcp/header
    guard='HOST_'+path.name.replace('.','_').upper()
    (out/path.name).write_text('#ifndef '+guard+'\n#define '+guard+'\n'+path.read_text(encoding='utf-8')+'\n#endif\n',encoding='utf-8')
engine = (mcp/'src/esp_mcp_engine.c').read_text(encoding='utf-8')
tool = (mcp/'src/esp_mcp_tool.c').read_text(encoding='utf-8')
args_body = engine[engine.index('static esp_err_t esp_mcp_tool_args_cb('):engine.index('static void esp_mcp_make_task_id(')]
required_body = tool[tool.index('static esp_err_t esp_mcp_tool_required_props_cb('):tool.index('static esp_mcp_tool_t *esp_mcp_tool_create_base(')]
(out/'mcp_args_under_test.h').write_text(args_body+'\n'+required_body,encoding='utf-8')
exe = out/'test_mcp_optional_args.exe'
subprocess.run([str(cc), '-Wall', '-I'+str(root/'tests/mcp/stubs'),
                '-I'+str(root/'tests/xiaozhi/stubs'), '-I'+str(out), '-I'+str(json),
                str(mcp/'src/esp_mcp_property.c'), str(json/'cJSON.c'),
                str(root/'tests/mcp/test_optional_args.c'), '-o',str(exe)],check=True)
subprocess.run([str(exe)],check=True)
exe = out/'test_utility_dsp.exe'
subprocess.run([str(cc), '-Wall','-Werror','-I'+str(root/'components/brookesia_app_mahjong/include'),
                str(root/'components/brookesia_app_mahjong/utility_dsp.c'),str(root/'tests/utilities/test_dsp.c'),
                '-o',str(exe)],check=True)
subprocess.run([str(exe)],check=True)

app = root/'components/brookesia_app_mahjong'
exe = out/'test_riichi_music.exe'
subprocess.run([str(cc),'-Wall','-Werror','-I'+str(app/'include'),
                str(app/'riichi_music.c'),str(app/'utility_dsp.c'),
                str(root/'tests/utilities/test_riichi_music.c'),'-o',str(exe)],check=True)
subprocess.run([str(exe)],check=True)

# Exercise the production streaming EOF/error branches with a stub decoder and
# audio sink. Mechanical C++ spelling conversion only, as in the service tests.
music=(app/'utility_service.cpp').read_text(encoding='utf-8')
finish=music[music.index('    void finish() {'):music.index('    bool open(')]
tick=music[music.index('    void tick() {'):music.index('\n};',music.index('    void tick() {'))]
body=(finish+tick).replace('    void finish()', 'static void finish(void)').replace('    void tick()', 'static void tick(void)')
body=body.replace('static_cast<unsigned>(uxTaskGetStackHighWaterMark(nullptr))','0u')
body=body.replace('reinterpret_cast<int16_t *>(pcm)','(int16_t *)pcm')
body=body.replace('std::min<size_t>(1920,count-pos)','((count-pos)<1920?(count-pos):1920)')
body=body.replace('esp_audio_dec_in_raw_t raw{}','esp_audio_dec_in_raw_t raw={0}')
body=body.replace('esp_audio_dec_out_frame_t frame{}','esp_audio_dec_out_frame_t frame={0}')
body=body.replace('esp_audio_dec_info_t info{}','esp_audio_dec_info_t info={0}')
body=body.replace('auto error=','int error=').replace('resampler={}','resampler=(utility_resampler_t){0}')
body=body.replace('mahjong::audio_play','audio_play')
(out/'music_tick_under_test.h').write_text(body,encoding='utf-8')
exe=out/'test_music_stream.exe'
subprocess.run([str(cc),'-Wall','-Werror','-I'+str(app/'include'),'-I'+str(out),
                str(app/'utility_dsp.c'),str(root/'tests/utilities/test_music_stream.c'),
                '-o',str(exe)],check=True)
subprocess.run([str(exe)],check=True)
# Run the actual ron service against the real calculator and preview inbox.
# The host C compiler needs only mechanical C++ syntax adaptation; locking is
# omitted because this harness is single-threaded and tests no concurrency.
services=(app/'mahjong_services.cpp').read_text(encoding='utf-8')
ron=services[services.index('bool tool_submit_ron_score('):services.index('bool tool_submit_ron_named_limit(')]
ron=ron.replace('    std::lock_guard<std::mutex> lock(mutex);','')
ron=ron.replace('std::snprintf','snprintf').replace('mahjong_score_t score{};','mahjong_score_t score={0};')
(out/'ron_service_under_test.h').write_text(ron,encoding='utf-8')
exe=out/'test_ron_service.exe'
subprocess.run([str(cc), '-Wall','-Werror','-I'+str(core/'include'),'-I'+str(out),
                *map(str,core.glob('*.c')),str(root/'tests/xiaozhi/test_ron_service.c'),
                '-o',str(exe)],check=True)
subprocess.run([str(exe)],check=True)
exe = out/'test_voice_followup.exe'
subprocess.run([str(cc), '-Wall','-Werror','-I'+str(app/'include'),
                str(app/'voice_followup.c'),str(root/'tests/xiaozhi/test_followup.c'),
                '-o',str(exe)],check=True)
subprocess.run([str(exe)],check=True)
