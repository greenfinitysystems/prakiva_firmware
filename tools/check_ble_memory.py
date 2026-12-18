"""Compile the pinned NimBLE allocator against SDK defaults and our scoped override."""
from pathlib import Path
import subprocess
import argparse
import os
import re
from host_tools import host_compiler
ROOT=Path(__file__).resolve().parent.parent

def main():
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('--images',action='store_true',help='Verify the final Xtensa allocators in both PSRAM-profile firmware ELFs');args=parser.parse_args()
    build=ROOT/'.pio/host-ble-memory';build.mkdir(parents=True,exist_ok=True)
    library=ROOT/'.pio/libdeps/esp32-s3-devkitc-1/NimBLE-Arduino/src'
    source=library/'nimble/esp_port/port/src/exp_nimble_mem.c'
    header=ROOT/'include/core/prakiva_nimble_memory.h'
    common=[str(host_compiler()),'cc','-std=c11','-O2','-DESP_PLATFORM=1',
        '-I'+str(ROOT/'tools/tests/ble-memory-stubs'),'-I'+str(library),
        '-I'+str(library/'nimble/esp_port/port/include')]
    for name,flags,psram in [('sdk-default',[],0),('external-flag-alone',['-DCONFIG_BT_NIMBLE_MEM_ALLOC_MODE_EXTERNAL=1'],0),('scoped-psram',['-include',str(header)],1)]:
        executable=build/(name+'.exe')
        subprocess.run([*common,*flags,'-DEXPECT_PSRAM='+str(psram),str(source),str(ROOT/'tools/tests/ble_memory_test.c'),'-o',str(executable)],check=True)
        subprocess.run([str(executable)],check=True,timeout=10)

    # Exercise the real PlatformIO middleware without importing or mutating PlatformIO.
    class Node:
        def __init__(self,path):self.path=path
        def get_abspath(self):return self.path
        def srcnode(self):return self
    class Environment:
        def __init__(self,value):self.value=value;self.middlewares=[]
        def GetProjectOption(self,*_):return self.value
        def subst(self,key):return str(build/("middleware "+self.value)) if key=="$BUILD_DIR" else str(ROOT)
        def File(self,path):return Node(path)
        def AddBuildMiddleware(self,callback,pattern):self.middlewares.append((callback,pattern))
    for mode in ['0','1']:
        env=Environment(mode);scope={'env':env,'Import':lambda _:None}
        exec(compile((ROOT/'scripts/configure_ble_memory.py').read_text(),'<BLE middleware>','exec'),scope)
        allocator=Node(str(source));transport=Node(str(ROOT/'src/transports/ble/prakiva_ble.cpp'))
        result=scope['configure_allocator'](env,allocator)
        assert (result is allocator)==(mode=='0')
        if mode=='1':
            generated=Path(result.get_abspath());assert 'prakiva_nimble_memory.h' in generated.read_text()
            executable=build/'generated-shim.exe'
            subprocess.run([*common,'-DEXPECT_PSRAM=1',str(generated),str(ROOT/'tools/tests/ble_memory_test.c'),'-o',str(executable)],check=True)
            subprocess.run([str(executable)],check=True,timeout=10)
        transport_source=Path(scope['configure_transport'](env,transport).get_abspath())
        assert '#define PRAKIVA_BLE_HOST_PSRAM '+mode in transport_source.read_text()
        for unrelated in [Node(str(ROOT/'src/main.cpp')),Node(str(library/'NimBLEDevice.cpp')),Node(str(library/'nimble/porting/npl/freertos/src/npl_os_freertos.c'))]:
            assert scope['configure_allocator'](env,unrelated) is unrelated
            assert scope['configure_transport'](env,unrelated) is unrelated
    bad=Environment('invalid')
    try:exec(compile((ROOT/'scripts/configure_ble_memory.py').read_text(),'<BLE middleware>','exec'),{'env':bad,'Import':lambda _:None})
    except RuntimeError:pass
    else:raise AssertionError('Invalid BLE memory option accepted')
    if args.images:
        core=Path(os.environ.get('PLATFORMIO_CORE_DIR',str(Path.home()/'.platformio')))
        objdump=core/'packages/toolchain-xtensa-esp-elf/bin/xtensa-esp32s3-elf-objdump.exe'
        for profile in ['esp32-s3-devkitc-1','esp32-s3-board']:
            image=ROOT/'.pio/build'/profile/'firmware.elf'
            symbols=subprocess.check_output([str(objdump),'-t',str(image)],text=True).splitlines()
            sections=subprocess.check_output([str(objdump),'-h',str(image)],text=True).splitlines()
            contents=image.read_bytes()
            for name,register in [('malloc','a11'),('calloc','a12')]:
                symbol=next(line.split() for line in symbols if line.split() and line.split()[-1]=='nimble_platform_mem_'+name)
                address,size=int(symbol[0],16),int(symbol[-2],16)
                section=next(line.split() for line in sections if len(line.split())>5 and line.split()[1]==symbol[-3])
                offset=int(section[5],16)+address-int(section[3],16)
                assert size>0 and 0<=offset<=len(contents)-size
                # Linked Xtensa property tables can make symbol-only disassembly
                # print words as data. Decode the exact linked function bytes raw.
                raw=build/(profile+'-'+name+'.bin');raw.write_bytes(contents[offset:offset+size])
                assembly=subprocess.check_output([str(objdump),'-D','-b','binary','-m','xtensa',str(raw)],text=True)
                assert re.search(r'movi(?:\.n)?\s+'+register+r',\s*(?:0x404|1028)\b',assembly),f'{profile}: linked {name} does not request SPIRAM | 8BIT; inspect disassembly'
                (build/(profile+'-'+name+'.txt')).write_text(assembly)
        print('Both linked ESP32-S3 images request 0x404 (SPIRAM | 8BIT) in malloc and calloc.')
    print('BLE memory policy passed: SDK precedence, PSRAM override, rollback, and isolation from controller/NPL/framework/task allocations.')

if __name__=='__main__':main()
