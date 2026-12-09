#ifdef NDEBUG
#undef NDEBUG
#endif
#include <Arduino.h>
#include <Preferences.h>
#include <ArduinoJson.h>
#include <cassert>
#include "core/prakiva_cycle_settings.h"
#include "scheduler/prakiva_policy_failure.h"
HostSerial Serial;
int main(){using namespace prakiva;
 assert(controllerCycleSeconds()==1);const unsigned opens=hostPreferenceOpens,reads=hostPreferenceReads;
 for(unsigned i=0;i<100000;++i)assert(controllerCycleSeconds()==1);
 assert(hostPreferenceOpens==opens&&hostPreferenceReads==reads);
 String error;assert(setControllerCycleSeconds(15,error)&&controllerCycleSeconds()==15);assert(!setControllerCycleSeconds(61,error)&&controllerCycleSeconds()==15);
 hostPreferenceWriteFail=true;assert(!setControllerCycleSeconds(7,error)&&controllerCycleSeconds()==15);hostPreferenceWriteFail=false;
 JsonDocument policy;InputFailureState state;double command=9;
 assert(validInputFailurePolicy(policy.as<JsonObjectConst>()));assert(!inputFailureCommand(policy.as<JsonObjectConst>(),0,state,command)&&command==9);
 policy["failure_mode"]="safe";policy["failure_grace_seconds"]=10;policy["safe_value"]=.25;assert(validInputFailurePolicy(policy.as<JsonObjectConst>()));
 state={};assert(!inputFailureCommand(policy.as<JsonObjectConst>(),100,state,command));assert(!inputFailureCommand(policy.as<JsonObjectConst>(),10099,state,command));assert(inputFailureCommand(policy.as<JsonObjectConst>(),10100,state,command)&&command==.25);
 state={};assert(!inputFailureCommand(policy.as<JsonObjectConst>(),11000,state,command)); // A recovered input restarts the grace period.
 policy["failure_grace_seconds"]=1;state={};assert(!inputFailureCommand(policy.as<JsonObjectConst>(),0xffffff00U,state,command));assert(inputFailureCommand(policy.as<JsonObjectConst>(),744,state,command));
 policy["safe_value"]=2;assert(!validInputFailurePolicy(policy.as<JsonObjectConst>()));policy["safe_value"]=0;policy["failure_grace_seconds"]=-1;assert(!validInputFailurePolicy(policy.as<JsonObjectConst>()));policy["failure_grace_seconds"]=.5;assert(!validInputFailurePolicy(policy.as<JsonObjectConst>()));
 puts("Production timing/failure policies passed: cached NVS reads, durable-setting failure, explicit grace/safe commands, recovery, range rejection and millis rollover.");
}
