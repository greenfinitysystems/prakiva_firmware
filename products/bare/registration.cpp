// Bare-board product: generic GPIO factories are registered by the platform.
// Add board-specific factories and native procedure registrations here.
// Sources under this product's drivers/ and procedures/ compile automatically.
#include "product/prakiva_product_extension.h"
#include "product/prakiva_product_procedures.h"

namespace prakiva {
bool registerProductDrivers(ComponentRegistry &) {
    return true;
}
bool registerProductProcedures() {
    return true;
}
}
