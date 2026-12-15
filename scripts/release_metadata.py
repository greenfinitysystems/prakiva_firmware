"""Validated platform identity plus independently versioned product releases."""
import json
import re
from pathlib import Path


def release_metadata(project_dir, product_dir):
    platform=json.loads((Path(project_dir)/"firmware_identity.json").read_text(encoding="utf-8"))
    release=json.loads((Path(product_dir)/"release.json").read_text(encoding="utf-8"))
    if set(platform)!={"firmware_version","firmware_build","hardware_family"}:
        raise ValueError("firmware_identity.json must contain only firmware_version, firmware_build and hardware_family")
    if set(release)!={"product_version","release_sequence"}:
        raise ValueError("Product release.json must contain only product_version and release_sequence")
    metadata={**platform,**release}
    for name,limit in [("firmware_version",32),("firmware_build",64),("hardware_family",32),("product_version",32)]:
        value=metadata[name]
        if not isinstance(value,str) or not re.fullmatch(r"[A-Za-z0-9_.+-]+",value) or len(value)>=limit:
            raise ValueError("Invalid release field: "+name)
    sequence=metadata["release_sequence"]
    if type(sequence) is not int or not 0<sequence<=0xffffffff:
        raise ValueError("Invalid product release_sequence")
    return metadata
