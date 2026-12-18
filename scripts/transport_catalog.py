"""Compile-time transport providers. Contracts are pure; runtime hooks are separate."""
from pathlib import Path
import json
import re
from product_spec import read_json, require


def load_transports(root, flags):
    root=Path(root).resolve()
    entries=read_json(root/'src/transports/catalog.json')
    require(isinstance(entries,dict) and entries, 'Transport catalogue must be a nonempty object')
    require(isinstance(flags,dict) and not set(flags)-set(entries) and all(type(v) is bool for v in flags.values()), 'Unknown transport selection or non-Boolean flag')
    require(isinstance(entries.get('http'),dict) and entries['http'].get('mandatory') is True, 'HTTP management transport is mandatory')
    protocols,operations,configuration_keys,providers=set(),set(),set(),set()
    selected=[];sources=[];libraries=[]
    for name,entry in entries.items():
        label='Transport '+name
        require(re.fullmatch(r'[a-z][a-z0-9_]{0,31}',name), label+': invalid ID')
        require(isinstance(entry,dict) and set(entry)=={'mandatory','protocols','configuration_key','connection_field','http_routes','operations','contract_header','endpoint_validator','configuration_validator','provider','sources','libraries'},label+': invalid descriptor fields')
        require(type(entry['mandatory']) is bool and type(entry['http_routes']) is bool,label+': invalid flags')
        require(not entry['mandatory'] or flags.get(name,True),label+' cannot be excluded')
        for key,seen,pattern in [('protocols',protocols,r'[a-z][a-z0-9-]{0,63}'),('operations',operations,r'[a-z][a-z0-9_]{0,63}')]:
            values=entry[key]
            require(isinstance(values,list) and (key!='protocols' or bool(values)),label+': invalid '+key)
            for value in values:
                require(isinstance(value,str) and re.fullmatch(pattern,value) and value not in seen,label+': invalid/duplicate '+key)
                seen.add(value)
        for key in ['configuration_key','connection_field']:
            value=entry[key]
            require(isinstance(value,str) and (not value or re.fullmatch(r'[a-z][a-z0-9_]{0,63}',value)),label+': invalid '+key)
        if entry['configuration_key']:
            require(entry['configuration_key'] not in configuration_keys,label+': duplicate configuration key')
            configuration_keys.add(entry['configuration_key'])
        for key in ['provider','endpoint_validator','configuration_validator']:
            value=entry[key]
            require((key=='configuration_validator' and value is None) or (isinstance(value,str) and re.fullmatch(r'[A-Za-z_][A-Za-z0-9_]*',value)),label+': invalid '+key)
        require(entry['provider'] not in providers,label+': duplicate provider symbol');providers.add(entry['provider'])
        header=entry['contract_header']
        require(isinstance(header,str) and re.fullmatch(r'[A-Za-z0-9_./-]+',header),label+': invalid contract header')
        header=(root/'include'/header).resolve()
        require(header.is_relative_to(root/'include/transports') and header.is_file(),label+': missing/escaped contract header')
        require(isinstance(entry['sources'],dict) and set(entry['sources'])=={'contract','runtime'},label+': sources requires contract/runtime lists')
        resolved={}
        for kind in ['contract','runtime']:
            values=entry['sources'][kind]
            require(isinstance(values,list) and values,label+': missing '+kind+' sources')
            resolved[kind]=[]
            for relative in values:
                require(isinstance(relative,str) and re.fullmatch(r'[A-Za-z0-9_./-]+',relative) and not Path(relative).is_absolute(),label+': invalid source path')
                path=(root/relative).resolve()
                require(path.is_relative_to(root/'src/transports') and path.is_file() and path.suffix=='.cpp',label+': missing/escaped source '+relative)
                resolved[kind].append(str(path))
        deps=entry['libraries']
        require(isinstance(deps,list) and all(isinstance(v,str) and '@' in v for v in deps),label+': pin library versions')
        entry={**entry,'sources':resolved,'contract_header':header.as_posix(),'compiled':entry['mandatory'] or flags.get(name,False)}
        entries[name]=entry
        if entry['compiled']:
            selected.append(name);sources.extend(resolved['contract']+resolved['runtime']);libraries.extend(deps)
    return {'catalogue':entries,'selected':selected,'sources':sorted(set(sources)),'libraries':sorted(set(libraries)),
            'protocols':[protocol for name in selected for protocol in entries[name]['protocols']]}


def transport_headers(selection):
    entries=selection['catalogue']
    contract=['#pragma once','#include "transports/prakiva_transport_contract.h"']
    contract += ['#include '+json.dumps(entry['contract_header'],ensure_ascii=False) for entry in entries.values() if entry['compiled']]
    contract += ['namespace prakiva {']
    for index,(name,entry) in enumerate(entries.items()):
        for field in ['protocols','operations']:
            values=entry[field]
            contract += ['static const char *const transport_'+field+'_'+str(index)+'[]={'+','.join(json.dumps(v) for v in values or [''])+'};']
    contract += ['static const EndpointTransportContract selectedTransportContracts[]={']
    for index,(name,entry) in enumerate(entries.items()):
        values=[json.dumps(name),'true' if entry['compiled'] else 'false','transport_protocols_'+str(index),str(len(entry['protocols'])),json.dumps(entry['configuration_key']),json.dumps(entry['connection_field']),'true' if entry['http_routes'] else 'false','transport_operations_'+str(index),str(len(entry['operations'])),entry['endpoint_validator'] if entry['compiled'] else 'nullptr',(entry['configuration_validator'] or 'nullptr') if entry['compiled'] else 'nullptr']
        contract += ['{'+','.join(values)+'},']
    contract += ['};','}']
    runtime=['#pragma once','#include "transports/prakiva_endpoint_transport.h"','namespace prakiva {']
    for name in selection['selected']:runtime += ['extern const EndpointTransportProvider '+entries[name]['provider']+';']
    runtime += ['static const EndpointTransportProvider *const selectedTransportProviders[]={'+','.join('&'+entries[name]['provider'] for name in selection['selected'])+'};','}']
    return {'transports/prakiva_selected_transport_contracts.h':'\n'.join(contract)+'\n',
            'transports/prakiva_selected_transport_providers.h':'\n'.join(runtime)+'\n'}
