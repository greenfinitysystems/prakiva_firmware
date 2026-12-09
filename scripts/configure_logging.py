"""Configure logging before framework/source environments are cloned."""
Import("env")

value = str(env.GetProjectOption("custom_developer_logging", "0")).strip()
if value not in ("0", "1"):
    raise RuntimeError("custom_developer_logging must be 0 or 1")
names = {"PRAKIVA_DEVELOPER_BUILD", "CORE_DEBUG_LEVEL"}
def name(define):
    return str(define[0] if isinstance(define, (tuple, list)) else define).split("=", 1)[0]
env.Replace(CPPDEFINES=[item for item in env.get("CPPDEFINES", []) if name(item) not in names])
env.Append(CPPDEFINES=[("PRAKIVA_DEVELOPER_BUILD", int(value)), ("CORE_DEBUG_LEVEL", 3 if value == "1" else 1)])
# Arduino appends CORE_DEBUG_LEVEL=0 later. BuildLibrary/BuildProgram remove this
# exact default while retaining our nonzero level in every cloned environment.
unflags = env.get("BUILD_UNFLAGS", []) or []
if isinstance(unflags, str):
    unflags = [unflags]
env.Replace(BUILD_UNFLAGS=[*unflags, "-DCORE_DEBUG_LEVEL=0"])
