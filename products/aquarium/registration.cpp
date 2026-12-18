#include "product/prakiva_product_procedures.h"

namespace prakiva {
// Native implementation helpers live in procedures/. Register each one here.
bool registerTimedOperation();

bool registerProductProcedures() {
    return registerTimedOperation();
}
}
