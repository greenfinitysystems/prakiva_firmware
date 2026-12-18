"""Strict per-product build selection. Pure helpers are shared with host checks."""
from pathlib import Path
import re
from product_spec import read_json, require
from transport_catalog import load_transports

CORE_DRIVERS = ['ResourceSensorDriver', 'RemoteHttpActuatorDriver', 'ProcedureActuatorDriver']

def load_build(root, product, filename='build.json'):
    root, product = Path(root).resolve(), Path(product).resolve()
    path = (product / filename).resolve()
    require(path.is_relative_to(product), 'Build manifest must be inside the selected product')
    data = read_json(path)
    require(isinstance(data, dict) and set(data) == {'schema_version','transports','drivers'}, 'build.json requires schema_version, transports and drivers only')
    require(type(data['schema_version']) is int and data['schema_version'] == 2, 'build.json schema_version must be 2; use drivers.platform and drivers.product')
    transports=load_transports(root,data['transports'])
    groups = data['drivers']
    require(isinstance(groups,dict) and set(groups)=={'platform','product'}, 'drivers requires platform and product lists')
    # Qualifiers exist only in the build graph; product/runtime IDs remain unchanged.
    ids=[]
    for scope in ('platform', 'product'):
        names=groups[scope]
        require(isinstance(names,list) and len(names)<=64 and all(isinstance(v,str) and re.fullmatch(r'[A-Za-z_][A-Za-z0-9_]{0,63}',v) for v in names) and len(set(names))==len(names), f'drivers.{scope}: invalid or duplicate selected driver IDs')
        ids += [scope+':'+name for name in names]
    catalogue = {}
    for scope, base, file in [('platform',root,root/'src/components/drivers/catalog.json'),('product',product,product/'drivers/catalog.json')]:
        if not file.exists():
            require(base == product, 'Missing platform driver catalogue')
            continue
        entries=read_json(file)
        require(isinstance(entries,dict), 'Driver catalogue must be an object')
        for name, entry in entries.items():
            require(isinstance(name,str) and re.fullmatch(r'[A-Za-z_][A-Za-z0-9_]{0,63}',name) and name not in CORE_DRIVERS, f'{file}: invalid/reserved driver ID {name}')
            label=scope+':'+name
            require(isinstance(entry,dict) and not set(entry)-{'header','factory','sources','libraries','requires'} and {'header','factory','sources'}<=set(entry), f'{label}: invalid catalogue entry')
            require(isinstance(entry['header'],str) and re.fullmatch(r'[A-Za-z0-9_./-]+',entry['header']) and '..' not in Path(entry['header']).parts, f'{label}: invalid header')
            # Use the exact owning header, rather than allowing include-path shadowing.
            header=((root/'include' if scope=='platform' else product)/entry['header']).resolve()
            header_root=root/'include/components/drivers' if scope=='platform' else product/'drivers'
            require(header.is_relative_to(header_root) and header.is_file(), f'{label}: invalid/missing driver header {entry["header"]}')
            require(isinstance(entry['factory'],str) and entry['factory'].startswith('new ') and not any(x in entry['factory'] for x in [';','\n','#','{','}']), f'{label}: factory must be a C++ new expression')
            require(isinstance(entry['sources'],list) and entry['sources'], f'{label}: source list required')
            sources=[]
            for relative in entry['sources']:
                require(isinstance(relative,str) and re.fullmatch(r'[A-Za-z0-9_./-]+',relative) and not Path(relative).is_absolute(), f'{label}: source must be a relative driver path')
                source=(base/relative).resolve()
                require(source.is_relative_to(base) and source.suffix=='.cpp' and source.is_file(), f'{label}: invalid/missing source {relative}')
                require(source.is_relative_to(root/'src/components/drivers') if base==root else source.is_relative_to(product/'drivers'), f'{label}: sources must be in drivers/')
                sources.append(str(source))
            libraries=entry.get('libraries',[])
            require(isinstance(libraries,list) and all(isinstance(v,str) and v and '@' in v for v in libraries), f'{label}: pin library versions')
            catalogue[scope+':'+name]={**entry,'id':name,'header':header.as_posix(),'sources':sources}
    selected,visiting=[],set()
    mandatory={'platform:'+name for name in CORE_DRIVERS}
    def visit(name):
        if name in mandatory or name in selected:return
        require(name in catalogue, f'Unknown selected driver/dependency: {name}; check its explicit catalogue source')
        require(name not in visiting, f'Driver dependency cycle: {name}')
        visiting.add(name)
        dependencies=catalogue[name].get('requires',[])
        require(isinstance(dependencies,list) and all(isinstance(v,str) and re.fullmatch(r'(platform|product):[A-Za-z_][A-Za-z0-9_]{0,63}',v) for v in dependencies), f'{name}: requires must use platform:ID or product:ID')
        for dependency in dependencies:visit(dependency)
        visiting.remove(name);selected.append(name)
    for name in ids:visit(name)
    require(len(selected)+len(CORE_DRIVERS)<=16, 'Build exceeds the 16 registered-driver factory capacity')
    ids=selected
    runtime_ids=[catalogue[name]['id'] for name in ids]
    duplicates=sorted({name for name in runtime_ids if runtime_ids.count(name)>1})
    require(not duplicates, f'Duplicate selected runtime IDs: {duplicates}; choose one catalogue source per ID')
    pins={}
    libraries={v for name in ids for v in catalogue[name].get('libraries',[])} | set(transports['libraries'])
    for library in sorted(libraries):
        package,version=library.rsplit('@',1)
        require(package not in pins or pins[package]==version, f'Conflicting versions of {package}')
        pins[package]=version
    return {'manifest':data,'catalogue':catalogue,'selected':ids,'compiled':CORE_DRIVERS+runtime_ids,
            'libraries':sorted(libraries),'transports':transports}

def validate_build_product(product, selection):
    """Concrete references must exist. Advertised options are capped by the build."""
    available=set(selection['compiled'])
    for component in product['components']:
        require(component['driver'] in available, f"Component {component['id']} needs excluded driver {component['driver']}; select it in build.json")
    hardware=product.get('hardware_capabilities',{})
    hardware['drivers']=[d for d in hardware.get('drivers',[]) if d['id'] in available]
    protocols=product.get('user_resource_capabilities',{}).get('supported_protocols',[])
    supported=set(selection['transports']['protocols'])
    protocols[:]=[protocol for protocol in protocols if protocol in supported]
    for resource in product['resources']:
        if resource.get('type')=='endpoint' or 'protocol' in resource:
            require(resource.get('protocol') in supported, f"Product resource {resource.get('id','?')} needs unknown/excluded protocol {resource.get('protocol')}; select its transport in build.json")
    require(not product.get('user_resource_capabilities') or bool(protocols), 'No endpoint protocols remain after build selection; advertise at least one compiled protocol')
    return product

def registration_header(selection):
    entries=[selection['catalogue'][name] for name in selection['selected']]
    lines=['#pragma once','// Generated from the selected product build.json.']
    lines += [f'#include "{header}"' for header in sorted({entry['header'] for entry in entries})]
    lines += ['namespace prakiva { namespace selected_build {']
    lines += [f'inline IComponent *factory_{index}() {{ return {entry["factory"]}; }}' for index,entry in enumerate(entries)]
    lines += ['inline bool registerDrivers(ComponentRegistry &registry) {']
    lines += [f'if (!registry.registerFactory("{name}", factory_{index})) return false;' for index,name in enumerate(entry['id'] for entry in entries)]
    return '\n'.join(lines+['return true;','}','} }',''])
