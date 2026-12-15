"""Validate the active product and fixed platform schema regression cases."""
from copy import deepcopy
from pathlib import Path
import json
import sys
import tempfile
import subprocess

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / 'scripts'))
from product_spec import expand_product


def main():
    # The active developer product is validated without aquarium-specific counts.
    expand_product(ROOT/'products/aquarium/product.json')
    expand_product(ROOT/'products/bare/product.json')
    path = ROOT / 'tools/tests/fixtures/aquarium-product.json'
    source = json.loads(path.read_text(encoding='utf-8'))
    expanded = expand_product(path)
    cli = subprocess.check_output([sys.executable, str(ROOT/'scripts/product_spec.py'), str(path)], text=True)
    assert json.loads(cli) == expanded  # Unicode units must survive Windows stdout/JSON escaping.
    assert expanded['specification']['schema_version'] == '3.0'
    assert expanded['specification']['product_id'] == 'prakiva_aquarium_rev1'
    assert len(expanded['components']) == 16 and len(expanded['capabilities']) == 12
    assert not {'mappings','sensor_sources','remote_actuators','legacy_user_components','channel_profiles','compatibility'} & expanded.keys()
    assert 'legacy_sensors' not in expanded['user_component_capabilities']
    components={c['id'] for c in expanded['components']}
    for capability in expanded['capabilities']:
        for channel in capability['channels']:
            assert set(channel['binding']) == {'component_id'} and channel['binding']['component_id'] in components
            assert 'destination' not in channel
            if capability['kind']=='actuator':assert channel['command']==('trigger' if channel['valueType']=='trigger' else 'state')
    assert 'trigger' in expanded['user_component_capabilities']['actuator_value_types']
    failures = 0
    with tempfile.TemporaryDirectory() as directory:
        temporary = Path(directory)
        def rejected(mutate):
            nonlocal failures
            candidate = deepcopy(source)
            mutate(candidate)
            target = temporary / 'candidate.json'
            target.write_text(json.dumps(candidate), encoding='utf-8')
            try:
                expand_product(target)
            except ValueError:
                failures += 1
                return
            raise AssertionError('Invalid product was accepted')
        rejected(lambda p: p.update(mappings=[]))
        rejected(lambda p: p['resources'].append(deepcopy(p['resources'][0])))
        rejected(lambda p: p['resources'][1].update(gpio=p['resources'][0]['gpio']))
        rejected(lambda p: p['resources'][0].update(sharing='shared'))
        rejected(lambda p: p['components'][0]['resources'].update(output='missing'))
        rejected(lambda p: p['components'][0]['resources'].update(output='water_temperature_gpio'))
        rejected(lambda p: p['components'][1]['resources'].update(output='lighting_white_gpio'))
        rejected(lambda p: p['capabilities'][0]['channels'][0].update(profile='missing'))
        rejected(lambda p: p['capabilities'][0]['channels'][0].update(binding={'component_id': 'missing'}))
        rejected(lambda p: p['capabilities'][0]['channels'][0].update(binding={'component_id': 'ph_sensor_driver'}))
        rejected(lambda p: p['capabilities'][0]['channels'][0].update(command='trigger'))
        rejected(lambda p: p['capabilities'][0]['channels'][0].update(min=100,max=0))
        rejected(lambda p: p['capabilities'][0]['channels'][0].update(min=float('nan')))
        rejected(lambda p: p['capabilities'][0]['channels'][0].update(suported_policies=[]))
        rejected(lambda p: p['capabilities'][0]['channels'].append(deepcopy(p['capabilities'][0]['channels'][0])))
        rejected(lambda p: p['capabilities'][-1]['channels'][0].update(binding={'procedure_id': 'unsafe_to_enable'}))
        rejected(lambda p: p['capabilities'][-1]['channels'][0].update(supportedPolicies=['resource_value']))
        rejected(lambda p: p['services']['rtc'].update(sda='water_temperature_gpio'))
        rejected(lambda p: p.update(compatibility='../outside.json'))
        rejected(lambda p: p['procedures']['operation_test'].update(implementation='lua'))
        rejected(lambda p: p['procedures']['operation_test'].update(entry_point='bad.entry'))
        rejected(lambda p: p['procedures']['operation_test'].update(source='procedure.wait(1)'))
        rejected(lambda p: p['procedures']['operation_test'].update(max_run_ms=0))
        rejected(lambda p: p['components'][-1].update(procedure_id='missing'))
        rejected(lambda p: p['components'][-1].update(component_type='virtual_actuator'))
        rejected(lambda p: p['procedures']['operation_test'].update(channels=[{'capability_id':'missing','channel_id':'output','safe_value':0}]))
        candidate = deepcopy(source)
        candidate['capabilities'][0]['channels'][0]['label'] = 'Override'
        target = temporary / 'candidate.json'
        target.write_text(json.dumps(candidate), encoding='utf-8')
        assert expand_product(target)['capabilities'][0]['channels'][0]['label'] == 'Override'
        target.write_text('{"specification":{},"specification":{}}', encoding='utf-8')
        try:
            expand_product(target)
        except ValueError as error:
            assert 'duplicate key' in str(error)
        else:
            raise AssertionError('Duplicate JSON key was accepted')
    print(f'Product schema v3: canonical bindings, no legacy projections, Unicode, profiles, RTC ownership and {failures} invalid declarations passed.')


if __name__ == '__main__': main()
