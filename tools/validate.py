"""Windows validation entry point. Never uploads, reboots or contacts a controller."""
from pathlib import Path
import argparse
import os
import subprocess
import sys

ROOT=Path(__file__).resolve().parent.parent

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--skip-build',action='store_true',help='Use an already completed PlatformIO build')
    parser.add_argument('--with-app',action='store_true',help='Also validate the sibling prakiva_app checkout')
    args=parser.parse_args()
    subprocess.run([sys.executable,str(ROOT/'tools/check_build_manifest.py')],cwd=ROOT,check=True)
    subprocess.run([sys.executable,str(ROOT/'tools/check_product_spec.py')],cwd=ROOT,check=True)
    if not args.skip_build:
        subprocess.run([sys.executable,'-m','platformio','run','-e','esp32-s3-devkitc-1'],cwd=ROOT,check=True)
    for script in ['check_ph_sensor.py','check_logging.py','check_product_workspace.py','check_ota_identity.py','check_authentication.py','check_system_diagnostics.py','check_product_definition.py','check_functions.py','check_endpoints.py','check_mqtt.py','check_transport_providers.py','check_ble_memory.py','check_events.py','check_control_pipeline.py','check_storage.py','check_recovery.py','check_history.py','check_memory.py','check_procedures.py']:
        subprocess.run([sys.executable,str(ROOT/'tools'/script)],cwd=ROOT,check=True)
    if args.with_app:
        app=ROOT.parent/'prakiva_app'
        if not (app/'package.json').exists():raise RuntimeError('Sibling prakiva_app checkout is required for --with-app')
        command=['cmd','/d','/c','npm.cmd','run','validate'] if os.name=='nt' else ['npm','run','validate']
        subprocess.run(command,cwd=app,check=True)
    print('Validation passed; no controller operations were performed.')

if __name__=='__main__':main()
