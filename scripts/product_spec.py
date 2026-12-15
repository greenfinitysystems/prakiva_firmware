"""Expand the developer-facing product schema into the existing firmware contract.

Pure Python, shared by PlatformIO and host/app contract checks. No controller I/O.
"""
from copy import deepcopy
from pathlib import Path
import argparse
import json
import math


def require(condition, message):
    if not condition:
        raise ValueError(message)


def read_json(path):
    def pairs(values):
        result = {}
        for key, value in values:
            require(key not in result, f'{path}: duplicate key {key}')
            result[key] = value
        return result
    def invalid_constant(value):
        raise ValueError(f'{path}: invalid JSON number {value}')
    return json.loads(Path(path).read_text(encoding='utf-8'), object_pairs_hook=pairs,
                      parse_constant=invalid_constant)


def indexed(entries, label):
    require(isinstance(entries, list), f'{label}: expected array')
    result = {}
    for entry in entries:
        require(isinstance(entry, dict) and isinstance(entry.get('id'), str) and entry['id'],
                f'{label}: each entry requires an id')
        require(entry['id'] not in result, f'{label}: duplicate id {entry["id"]}')
        result[entry['id']] = entry
    return result


def expand_product(path):
    path = Path(path).resolve()
    source = read_json(path)
    require(source.get('specification', {}).get('schema_version') == '3.0',
            'Product authoring schema_version must be 3.0')
    allowed = {'specification', 'resources', 'services', 'components', 'channel_profiles',
               'capabilities', 'user_resource_capabilities', 'user_component_capabilities',
               'history_policy', 'procedures', 'hardware_capabilities'}
    require(not source.keys() - allowed, f'Unknown product fields: {source.keys() - allowed}')
    product = deepcopy(source)
    profiles = product.pop('channel_profiles', {})
    require(isinstance(profiles, dict), 'channel_profiles must be an object')
    resources = indexed(product.get('resources'), 'resources')
    components = indexed(product.get('components'), 'components')
    capabilities = indexed(product.get('capabilities'), 'capabilities')
    procedures = product.get('procedures', {})
    require(isinstance(procedures, dict) and len(procedures) <= 8, 'Maximum eight built-in procedures')
    import re
    identifier = lambda value: isinstance(value, str) and re.fullmatch(r'[A-Za-z_][A-Za-z0-9_]{0,63}', value)
    for name, definition in procedures.items():
        require(identifier(name) and isinstance(definition, dict), 'Invalid built-in procedure')
        require(definition.get('implementation') == 'native' and identifier(definition.get('entry_point')),
                f'{name}: native entry point required')
        require(not definition.keys() - {'implementation', 'entry_point', 'channels', 'max_run_ms', 'dependencies',
                'sensor_dependencies', 'resource_dependencies', 'actuator_dependencies', 'endpoint_actions'},
                f'{name}: unknown built-in procedure field')
        require(type(definition.get('max_run_ms')) is int and 1 <= definition['max_run_ms'] <= 86400000,
                f'{name}: invalid maximum duration')
        require(isinstance(definition.get('channels'), list) and len(definition['channels']) <= 16,
                f'{name}: invalid channel ownership declaration')
        for collection in ('dependencies', 'sensor_dependencies', 'resource_dependencies', 'actuator_dependencies', 'endpoint_actions'):
            require(isinstance(definition.get(collection), list) and len(definition[collection]) <= 24
                    and all(identifier(item) for item in definition[collection]), f'{name}: invalid {collection}')
    require(len(resources) <= 32 and len(components) <= 32 and (components or product.get('hardware_capabilities', {}).get('drivers')), 'Product registry capacity exceeded')
    require(len({r.get('gpio') for r in resources.values() if r.get('type') == 'gpio'}) ==
            sum(r.get('type') == 'gpio' for r in resources.values()), 'GPIO resources must have unique pins; share a resource ID instead')
    for resource in resources.values():
        require(resource.get('sharing', 'exclusive') in ('exclusive', 'shared'),
                f'{resource["id"]}: invalid sharing mode')
        if resource.get('sharing') == 'shared':
            require(resource.get('direction') in ('input', 'bus'),
                    f'{resource["id"]}: outputs cannot have shared ownership')
        if resource.get('type') == 'gpio':
            require(type(resource.get('gpio')) is int and 0 <= resource['gpio'] <= 48,
                    f'{resource["id"]}: invalid ESP32-S3 GPIO')
    hardware = product.get('hardware_capabilities')
    if hardware is not None:
        require(isinstance(hardware, dict) and isinstance(hardware.get('drivers'), list) and 0 < len(hardware['drivers']) <= 16, 'Invalid hardware driver catalogue')
        drivers = indexed(hardware['drivers'], 'hardware drivers')
        for driver in drivers.values():
            require(driver.get('kind') in ('sensor', 'actuator') and isinstance(driver.get('label'), str) and isinstance(driver.get('resources'), dict) and driver['resources'] and isinstance(driver.get('settings'), dict), 'Invalid hardware driver metadata')
            require(all(role in ('digital_input','digital_output','adc_input','pwm_output') for role in driver['resources'].values()), 'Unknown GPIO role')
            for name, setting in driver['settings'].items():
                require(isinstance(setting,dict) and setting.get('type') in ('bool','number','string') and 'default' in setting, 'Invalid driver setting schema')
        for resource in resources.values():
            if resource.get('user_assignable'):
                require(resource.get('type') == 'gpio' and isinstance(resource.get('capabilities'),list) and resource['capabilities'], 'Assignable GPIO needs advertised capabilities')
    users = {}
    for component in components.values():
        require(component.get('driver') and component.get('component_type'),
                f'{component["id"]}: driver and component_type required')
        require(component['component_type'] != 'virtual_actuator' and 'inputs' not in component and 'actuators' not in component,
                f'{component["id"]}: declare operation dependencies on its procedure')
        if component['driver'] == 'ProcedureActuatorDriver':
            require(component.get('procedure_id') in procedures, f'{component["id"]}: missing product procedure')
        for port, reference in component.get('resources', {}).items():
            require(isinstance(reference, str) and reference in resources,
                    f'{component["id"]}.{port}: unknown resource {reference}')
            if port in ('output', 'data'):
                require(resources[reference].get('direction') == ('output' if port == 'output' else 'input'),
                        f'{component["id"]}.{port}: incompatible GPIO direction')
            users.setdefault(reference, []).append(component)
    # Sharing is a product wiring decision, not a duplicate catalogue of driver names.
    for reference, owners in users.items():
        if len(owners) > 1:
            require(resources[reference].get('sharing') == 'shared' or resources[reference].get('allow_multiple_writers') is True,
                    f'{reference}: conflicting component ownership')

    channel_fields = {'id', 'label', 'profile', 'binding', 'command', 'valueType',
                      'unit', 'min', 'max', 'supportedPolicies'}
    profile_fields = channel_fields - {'id', 'profile', 'binding'}
    for name, profile in profiles.items():
        require(isinstance(profile, dict) and not profile.keys() - profile_fields,
                f'Invalid channel profile {name}')
    for capability in capabilities.values():
        require(capability.get('kind') in ('sensor', 'actuator'), f'{capability["id"]}: invalid kind')
        channels = indexed(capability.get('channels'), capability['id'] + '.channels')
        require(channels, f'{capability["id"]}: no channels')
        for channel in channels.values():
            context = f'{capability["id"]}.{channel["id"]}'
            require(not channel.keys() - channel_fields, f'{context}: unknown channel fields')
            profile = channel.pop('profile', None)
            require(profile in profiles, f'{context}: unknown profile {profile}')
            merged = {**deepcopy(profiles[profile]), **channel}
            binding = merged.get('binding', {})
            require(isinstance(binding, dict), f'{context}: binding must be an object')
            require('procedure_id' not in binding,
                    f'{context}: procedure bindings require the future ownership/cancellation runner')
            require(set(binding) == {'component_id'} and isinstance(binding['component_id'], str)
                    and binding['component_id'] in components,
                    f'{context}: binding requires a known component_id')
            component = components[binding['component_id']]
            sensor = capability['kind'] == 'sensor'
            require((component['component_type'] == 'sensor') == sensor, f'{context}: incompatible component kind')
            value_type = merged.get('valueType')
            require(value_type in ('analog', 'binary', 'trigger'), f'{context}: invalid value_type')
            if sensor:
                require(value_type == 'analog' and 'command' not in merged,
                        f'{context}: sensor channels cannot issue commands')
            else:
                require(merged.get('command') == ('trigger' if value_type == 'trigger' else 'state'),
                        f'{context}: command must agree with value_type')
            if sensor or value_type == 'analog':
                require(type(merged.get('min')) in (int, float) and type(merged.get('max')) in (int, float)
                        and math.isfinite(merged['min']) and math.isfinite(merged['max'])
                        and merged['min'] < merged['max'], f'{context}: invalid range')
            policies = merged.get('supportedPolicies', [])
            require(isinstance(policies, list) and all(isinstance(p, str) for p in policies),
                    f'{context}: supported_policies must be an array of strings')
            require(not sensor or not policies, f'{context}: sensors cannot own policies')
            require(value_type != 'trigger' or set(policies) <= {'trigger', 'event_control'},
                    f'{context}: trigger channels cannot use state policies')
            merged.setdefault('label', capability.get('name', capability['id']))
            if sensor:
                unit = merged.get('unit', 'n/a')
                require('unit' not in component or component['unit'] == unit,
                        f'{context}: conflicting component units')
                component['unit'] = unit
            else:
                pass
            channel.clear()
            channel.update(merged)
    for name, definition in procedures.items():
        owned = set()
        for target in definition['channels']:
            require(isinstance(target, dict) and not target.keys() - {'capability_id', 'channel_id', 'safe_value', 'completion_value'},
                    f'{name}: invalid owned channel')
            require(identifier(target.get('capability_id')) and identifier(target.get('channel_id')), f'{name}: invalid channel ID')
            cap = capabilities.get(target['capability_id'], {})
            channel = next((c for c in cap.get('channels', []) if c['id'] == target['channel_id']), {})
            require(cap.get('kind') == 'actuator' and channel.get('command') == 'state', f'{name}: requires a state channel')
            component = channel['binding']['component_id']
            require(component not in owned, f'{name}: duplicate owned driver alias')
            owned.add(component)
            for field in ('safe_value', 'completion_value'):
                if field == 'completion_value' and field not in target:
                    continue
                value = target.get(field)
                require(type(value) in (int, float) and math.isfinite(value) and 0 <= value <= 1,
                        f'{name}: {field} must be normalized 0-1')
        for field, sensor in [('sensor_dependencies', True), ('actuator_dependencies', False)]:
            require(all(item in components and (components[item]['component_type'] == 'sensor') == sensor
                        for item in definition[field]), f'{name}: unknown product {field}')
    rtc = product.get('services', {}).get('rtc')
    if rtc is None:
        return product
    require(set(rtc) == {'sda', 'scl'} and rtc['sda'] != rtc['scl'], 'RTC requires distinct sda/scl resources')
    for port, reference in rtc.items():
        require(reference in resources and resources[reference].get('type') == 'gpio'
                and resources[reference].get('direction') == 'bus' and reference not in users,
                f'RTC {port}: invalid or already owned resource')
    return product


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('product', type=Path)
    parser.add_argument('--output', type=Path)
    args = parser.parse_args()
    text = json.dumps(expand_product(args.product), ensure_ascii=args.output is None,
                      separators=(',', ':'), allow_nan=False)
    if args.output:
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(text, encoding='utf-8')
    else:
        # ASCII stdout also works in Windows shells whose default encoding is not UTF-8.
        print(text)


if __name__ == '__main__':
    main()
