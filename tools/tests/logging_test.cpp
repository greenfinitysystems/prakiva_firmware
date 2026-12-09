#include "core/prakiva_log.h"
#include <cassert>
LogSerial Serial;
int main(){
    int evaluated=0;std::string expected;
    PRAKIVA_LOGE("TEST","error %d",++evaluated);
    PRAKIVA_LOGW("TEST","warning %d",++evaluated);
    PRAKIVA_LOGI("TEST","info %d",++evaluated);
    PRAKIVA_LOGD("TEST","PRAKIVA_DEBUG_ONLY_MARKER %d",++evaluated);
#if PRAKIVA_LOG_LEVEL < 4
    PRAKIVA_LOGD("TEST","%d",disabled_argument_must_not_be_compiled);
#endif
#if PRAKIVA_LOG_LEVEL >= 1
    expected+="[E][TEST] error 1\n";
#endif
#if PRAKIVA_LOG_LEVEL >= 2
    expected+="[W][TEST] warning 2\n";
#endif
#if PRAKIVA_LOG_LEVEL >= 3
    expected+="[I][TEST] info 3\n";
#endif
#if PRAKIVA_LOG_LEVEL >= 4
    expected+="[D][TEST] PRAKIVA_DEBUG_ONLY_MARKER 4\n";
#endif
    assert(Serial.text==expected&&evaluated==PRAKIVA_LOG_LEVEL);
    // Zero-argument messages and statement safety also work inside conditionals.
    if(true)PRAKIVA_LOGI("TEST","ready");else ++evaluated;
    if(false)PRAKIVA_LOGE("TEST","unused");else assert(evaluated==PRAKIVA_LOG_LEVEL);
}
