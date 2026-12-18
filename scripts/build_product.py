"""Compile only the selected product's registration, drivers and procedures."""
from hashlib import sha256
from pathlib import Path
import sys
Import("env")
project_dir=Path(env.subst("$PROJECT_DIR"))
sys.path.insert(0,str(project_dir/"scripts"))
from product_workspace import selected_product
product_dir=selected_product(project_dir,env.GetProjectOption("custom_product_dir"))
product_env=env.Clone()
product_env.AppendUnique(CPPPATH=[str(project_dir/"include"),str(product_dir)]+
    [path for library in env.GetLibBuilders() if library.is_dependent for path in library.get_include_dirs()])
selection_data=env['PRAKIVA_BUILD_SELECTION']
selected_sources=sorted({str(Path(source).relative_to(product_dir)).replace('\\','/') for name in selection_data['selected'] for source in selection_data['catalogue'][name]['sources'] if Path(source).is_relative_to(product_dir)})
sources="+<registration.cpp> +<procedures/*.cpp> +<procedures/**/*.cpp> "+' '.join('+<'+source+'>' for source in selected_sources)
# Changing products in the same environment must not reuse another product's archive.
selection=sha256((str(product_dir)+sources).encode("utf-8")).hexdigest()[:8]
env.Append(LIBS=[product_env.BuildLibrary("$BUILD_DIR/product-"+selection,
    str(product_dir),src_filter=sources)])
