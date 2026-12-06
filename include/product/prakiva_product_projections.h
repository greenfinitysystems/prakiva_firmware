#pragma once
#include <Arduino.h>
namespace prakiva {
// Boot-owned views derived from the compiled product plus committed user declarations.
// Regenerate every boot; persisting/reloading a static cache loses user topology.
struct ProductProjectionSet {
    String capabilitiesJson;
    String runtimeManifestJson;
};
}
