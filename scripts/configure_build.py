"""Resolve product build.json before dependency discovery or source compilation."""
from pathlib import Path
import json
import sys
Import('env')
root=Path(env.subst('$PROJECT_DIR'))
sys.path.insert(0,str(root/'scripts'))
from product_workspace import selected_product
from build_manifest import load_build, registration_header
from transport_catalog import transport_headers
product=selected_product(root,env.GetProjectOption('custom_product_dir'))
selection=load_build(root,product,env.GetProjectOption('custom_build_manifest','build.json'))
env['PRAKIVA_BUILD_SELECTION']=selection
generated=Path(env.subst('$BUILD_DIR'))/'generated_include'
for relative,text in {
    'product/prakiva_selected_drivers.h':registration_header(selection),
    'core/prakiva_build_features.h':'#pragma once\n'+''.join('#define PRAKIVA_'+name.upper()+'_ENABLED '+str(int(entry['compiled']))+'\n' for name,entry in selection['transports']['catalogue'].items()),
    'core/prakiva_build_manifest.h':'#pragma once\nnamespace prakiva { inline constexpr char BUILD_MANIFEST[] = R"BUILD('+json.dumps({'schema_version':1,'mandatory':['http','rtc'],'transports':{name:entry['compiled'] for name,entry in selection['transports']['catalogue'].items() if not entry['mandatory']},'drivers':selection['compiled']},separators=(',',':'))+')BUILD"; }\n'
    ,**transport_headers(selection['transports'])
}.items():
    path=generated/relative;path.parent.mkdir(parents=True,exist_ok=True)
    if not path.exists() or path.read_text(encoding='utf-8')!=text:path.write_text(text,encoding='utf-8')
env.Prepend(CPPPATH=[str(generated)])
dependencies=list(env.GetProjectOption('lib_deps',[]))+selection['libraries']
pins={}
for library in dependencies:
    if '@' not in library:continue
    package,version=library.rsplit('@',1)
    if package in pins and pins[package]!=version:raise ValueError('Conflicting build library versions: '+package)
    pins[package]=version
env.GetProjectConfig().set('env:'+env['PIOENV'],'lib_deps',list(dict.fromkeys(dependencies)))

driver_root=(root/'src/components/drivers').resolve()
core_sources={str((driver_root/name).resolve()) for name in ['prakiva_driver_registration.cpp','prakiva_remote_http_actuator_driver.cpp']}
transport_root=(root/'src/transports').resolve()
transport_core={str((transport_root/name).resolve()) for name in ['prakiva_transport_contract.cpp','prakiva_endpoint_transport.cpp']}
transport_sources=set(selection['transports']['sources'])
included={source for name in selection['selected'] for source in selection['catalogue'][name]['sources']}
def select_source(build_env,node):
    source=str(Path(node.srcnode().get_abspath()).resolve())
    if Path(source).is_relative_to(driver_root) and source not in core_sources and source not in included:return None
    if Path(source).is_relative_to(transport_root) and source not in transport_core and source not in transport_sources:return None
    return node
# Apply the same ceiling before PlatformIO dependency discovery, not only compilation.
# This prevents cached unselected libraries from being rediscovered, without globally
# ignoring a library that another selected feature may legitimately need transitively.
filters=env.get('SRC_FILTER') or env.GetProjectOption('build_src_filter',['+<*>'])
if isinstance(filters,str):filters=[filters]
excluded=[]
for directory,allowed in [(driver_root,core_sources|included),(transport_root,transport_core|transport_sources)]:
    for source in sorted(directory.rglob('*.cpp')):
        if str(source.resolve()) not in allowed:
            excluded.append('-<'+source.relative_to((root/'src').resolve()).as_posix()+'>')
env.Replace(SRC_FILTER=list(filters)+excluded)
env.AddBuildMiddleware(select_source,'*')
print('[BUILD MANIFEST] '+str(product.name)+': '+str(len(selection['compiled']))+' drivers; transports='+str(selection['transports']['selected']))
