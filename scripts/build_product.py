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
sources="+<registration.cpp> +<drivers/*.cpp> +<drivers/**/*.cpp> +<procedures/*.cpp> +<procedures/**/*.cpp>"
# Changing products in the same environment must not reuse another product's archive.
selection=sha256((str(product_dir)+sources).encode("utf-8")).hexdigest()[:8]
env.Append(LIBS=[product_env.BuildLibrary("$BUILD_DIR/product-"+selection,
    str(product_dir),src_filter=sources)])
