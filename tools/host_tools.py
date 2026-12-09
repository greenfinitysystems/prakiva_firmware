"""Pinned, cached Windows host compiler for production-code regression checks."""
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parent.parent

def host_compiler():
    target = ROOT / '.pio/host-tools'
    compiler = target / 'ziglang/zig.exe'
    if not compiler.exists():
        subprocess.run([sys.executable, '-m', 'pip', 'install', '--target', str(target), 'ziglang==0.13.0'], check=True)
    return compiler
