"""Pinned Lua sources for production builds, independent of the experiment cache."""
Import("env")
from pathlib import Path
import hashlib
import tarfile
import urllib.request

root = Path(env.subst("$PROJECT_DIR"))
cache = root / ".pio/runtime-sources"
cache.mkdir(parents=True, exist_ok=True)
archive = cache / "lua-5.5.1.tar.gz"
if not archive.exists():
    urllib.request.urlretrieve("https://www.lua.org/ftp/lua-5.5.1.tar.gz", archive)
if hashlib.sha256(archive.read_bytes()).hexdigest() != "1c4b4068d67061f2a2231ad2b5422e77acea1487ea9890f6320af614f4373dce":
    raise RuntimeError("Lua archive SHA256 mismatch")
source = cache / "lua-5.5.1/src"
if not source.exists():
    with tarfile.open(archive) as tar:
        tar.extractall(cache, filter="data")
env.Prepend(CPPPATH=[str(source)])
env.Append(CPPDEFINES=[("LUAI_MAXCCALLS",40)])
# Standard libraries are deliberately not exposed or compiled into the runtime.
core = ["lapi", "lauxlib", "lcode", "lctype", "ldebug", "ldo", "ldump", "lfunc", "lgc",
        "llex", "lmem", "lobject", "lopcodes", "lparser", "lstate", "lstring", "ltable",
        "ltm", "lundump", "lvm", "lzio"]
env.BuildSources("$BUILD_DIR/lua", str(source), src_filter=" ".join("+<" + p + ".c>" for p in core))
