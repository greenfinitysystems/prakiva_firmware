"""Generate real selected transport contracts for deterministic host builds."""
from pathlib import Path
import sys
ROOT=Path(__file__).resolve().parent.parent
sys.path.insert(0,str(ROOT/'scripts'))
from transport_catalog import load_transports,transport_headers

def prepare_transports(build,ble=True,mqtt=False):
    selection=load_transports(ROOT,{'ble':ble,'mqtt':mqtt})
    directory=Path(build)/'transport_include'
    for name,text in transport_headers(selection).items():
        path=directory/name;path.parent.mkdir(parents=True,exist_ok=True);path.write_text(text,encoding='utf-8')
    sources=[ROOT/'src/transports/prakiva_transport_contract.cpp']
    sources += [Path(source) for name in selection['selected'] for source in selection['catalogue'][name]['sources']['contract']]
    return directory,sources
