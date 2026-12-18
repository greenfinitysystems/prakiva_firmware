"""Compile the actual Lua engine with a synthetic host for the handbook examples."""
from pathlib import Path
import sys, subprocess, concurrent.futures, json, hashlib
HERE=Path(__file__).resolve().parent;FW=HERE.parents[1]
sys.path.insert(0,str(FW/'tools'))
from host_tools import host_compiler
BUILD=FW/'.pio/handbook-examples';BUILD.mkdir(exist_ok=True)
compiler=host_compiler();lua=FW/'.pio/runtime-sources/lua-5.5.1/src'
core='lapi lauxlib lcode lctype ldebug ldo ldump lfunc lgc llex lmem lobject lopcodes lparser lstate lstring ltable ltm lundump lvm lzio'.split()
sources=[lua/(n+'.c') for n in core]+[FW/'src/scripting/prakiva_lua_engine.cpp',HERE/'validate_examples.cpp']
def compile_one(p):
    target=BUILD/(p.stem+'.o')
    cmd=[str(compiler),'c++' if p.suffix=='.cpp' else 'cc','-O2','-DPRAKIVA_HOST_TEST','-DLUAI_MAXCCALLS=40','-I'+str(lua),'-I'+str(FW/'include'),'-I'+str(FW/'.pio/libdeps/esp32-s3-devkitc-1/ArduinoJson/src'),'-c',str(p),'-o',str(target)]
    subprocess.run(cmd,check=True,capture_output=True)
    return target
with concurrent.futures.ThreadPoolExecutor(max_workers=6) as pool:objects=list(pool.map(compile_one,sources))
exe=BUILD/'handbook-examples.exe';subprocess.run([str(compiler),'c++',*map(str,objects),'-o',str(exe)],check=True)
result=subprocess.run([str(exe)],cwd=FW,capture_output=True,text=True,timeout=20)
(HERE/'example-validation.json').write_text(json.dumps({'production_engine':'src/scripting/prakiva_lua_engine.cpp','example_sha256':{p.name:hashlib.sha256(p.read_bytes()).hexdigest() for p in (HERE/'examples').glob('*.lua')},'exit_code':result.returncode,'stdout':result.stdout,'stderr':result.stderr,'scope':'Synthetic host only; no GPIO, network, declaration admission or on-device timing qualification.'},indent=2),encoding='utf-8')
print(result.stdout,result.stderr)
if result.returncode:raise SystemExit(result.returncode)
