"""Resolve one complete product directory for a PlatformIO environment."""
from pathlib import Path


def selected_product(project_dir, selection):
    root = Path(project_dir).resolve()
    directory = (root / selection).resolve()
    if not directory.is_relative_to(root / "products"):
        raise ValueError("custom_product_dir must be inside the products directory")
    for filename in ("product.json", "build.json", "registration.cpp", "release.json", "ota_public.pem"):
        if not (directory / filename).is_file():
            raise ValueError(f"Selected product is missing {filename}: {directory}")
    return directory
