#include "product/prakiva_product_procedures.h"
#include "scripting/prakiva_native_procedure.h"
namespace prakiva {
namespace {
// Migrated developer operation example. Execution state, cancellation and
// deadlines belong to the common runtime, not to an actuator driver.
struct TimedOperationState {uint32_t step;};
NativeProcedureStep timedOperation(NativeProcedureContext &,TimedOperationState &state){
    if(state.step++==0)return NativeProcedureStep::wait(10000);
    return NativeProcedureStep::complete();
}
}
bool registerProductProcedures(){
    static const auto timed=nativeProcedure<TimedOperationState,timedOperation>("timed_operation");
    return registerNativeProcedure(timed);
}
}
