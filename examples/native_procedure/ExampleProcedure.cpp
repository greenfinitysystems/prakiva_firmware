#include "scripting/prakiva_native_procedure.h"
namespace prakiva {
namespace {
struct ExampleState {unsigned step;};
NativeProcedureStep exampleStep(NativeProcedureContext &,ExampleState &state) {
    // Each invocation owns its state. Return waits; never block the controller.
    if(state.step++==0)return NativeProcedureStep::wait(1000);
    return NativeProcedureStep::complete();
}
}
// Call this from registerProductProcedures() in the product registration.cpp.
// Declare the matching entry_point and channel permissions in product.json.
bool registerExampleProcedure() {
    static const auto entry=nativeProcedure<ExampleState,exampleStep>("example_step");
    return registerNativeProcedure(entry);
}
}
