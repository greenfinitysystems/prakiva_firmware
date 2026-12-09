"""Compile product extensions after PlatformIO has resolved framework/libraries."""
Import("env")
product_env=env.Clone()
product_env.AppendUnique(CPPPATH=["$PROJECT_DIR/include","$PROJECT_DIR/product"]+
    [path for library in env.GetLibBuilders() if library.is_dependent for path in library.get_include_dirs()])
env.Append(LIBS=[product_env.BuildLibrary("$BUILD_DIR/product", "$PROJECT_DIR/product",
    src_filter="+<registration.cpp> +<drivers/*.cpp> +<drivers/**/*.cpp> +<procedures/*.cpp> +<procedures/**/*.cpp>")])
