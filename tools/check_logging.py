"""Compile/preprocess logging contracts without running generated executables."""
from pathlib import Path
import argparse
import re
import subprocess
from host_tools import host_compiler
ROOT=Path(__file__).resolve().parent.parent

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--images',action='store_true',help='Also verify completed normal/developer firmware images')
    args=parser.parse_args()
    build=ROOT/'.pio/host-logging';build.mkdir(parents=True,exist_ok=True)
    base=[str(host_compiler()),'c++','-O2','-Werror=format','-I'+str(ROOT/'tools/tests/logging-stubs'),'-I'+str(ROOT/'include'),'-I'+str(ROOT/'products/aquarium'),str(ROOT/'tools/tests/logging_test.cpp')]
    for name,flags,level in [(str(level),['-DPRAKIVA_LOG_LEVEL='+str(level)],level) for level in range(5)]+[('developer',['-DPRAKIVA_DEVELOPER_BUILD=1'],4),('normal',[],3)]:
        subprocess.run([*base,*flags,'-c','-o',str(build/(name+'.obj'))],check=True)
        expanded=subprocess.run([*base,*flags,'-E','-P'],capture_output=True,text=True,check=True).stdout
        body=expanded[expanded.rfind('int main()'):]
        assert ('PRAKIVA_DEBUG_ONLY_MARKER' in body)==(level==4),'Debug format must be preprocessed out'
        assert body.count('Serial.printf(')==level+(2 if level>=3 else 1 if level>=1 else 0)
        (build/(name+'.preprocessed.txt')).write_text(body)
    invalid=subprocess.run([*base,'-DPRAKIVA_LOG_LEVEL=5','-c','-o',str(build/'invalid.obj')],capture_output=True,text=True)
    assert invalid.returncode and 'PRAKIVA_LOG_LEVEL must be' in invalid.stderr
    for folder in ['src','include','products','examples']:
        for file in (ROOT/folder).rglob('*'):
            if '.pio' in file.relative_to(ROOT).parts:continue # Standalone example build/dependency output is generated.
            if file.suffix not in ('.cpp','.h') or file.name=='prakiva_log.h':continue
            source=file.read_text(encoding='utf-8-sig')
            assert not re.search(r'Serial\.(?:print|printf|println)\s*\(|serializeJson\s*\([^;]*\bSerial\b',source),f'Direct serial log in {file}'
            for tag in re.findall(r'PRAKIVA_LOG[EWID]\("([^"]+)"',source):
                assert re.fullmatch(r'[A-Z][A-Z0-9_]*',tag),f'Nonstandard tag: {tag}'
    print('Logging compiler checks passed: all levels, developer default, disabled argument/string removal, format checking, invalid-level rejection and project-wide log ownership. No test executable was run.')
    if args.images:
        debug=b'[D][%s] Registered %u driver factories'
        error=b'[E][%s] LittleFS mount failed'
        for profile in ['esp32-s3-devkitc-1','esp32-s3-devkitc-1-dev']:
            binary=(ROOT/'.pio/build'/profile/'firmware.bin').read_bytes()
            assert (debug in binary)==profile.endswith('-dev'),f'{profile}: unexpected DEBUG filtering'
            assert error in binary,f'{profile}: error logging missing'
        print('Firmware image checks passed: DEBUG inventory is developer-only; error logs remain in both profiles.')

if __name__=='__main__':main()
