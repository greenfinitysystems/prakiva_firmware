#include "core/prakiva_auth_worker.h"
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/semphr.h>
#include <esp_timer.h>
#include <mbedtls/md.h>
#include <atomic>

namespace prakiva {
namespace {
constexpr uint32_t BATCH_ROUNDS=128,WORKER_STACK_BYTES=4096;
struct Input {uint8_t password[AUTH_PASSWORD_BYTES]={},salt[AUTH_SALT_BYTES]={};size_t length=0;};
struct Worker {
    Input input;uint8_t result[AUTH_HASH_BYTES]={};uint32_t id=0;
    AuthHashState state=AuthHashState::Idle;bool cancelled=false;
    uint64_t finishedAtMs=0,started=0,completed=0,failed=0,cancelledCount=0,lastUs=0,maxUs=0,maxBatchUs=0;
} worker;
SemaphoreHandle_t mutex=nullptr;TaskHandle_t task=nullptr;
std::atomic<uint32_t> cancelledId{0};
struct Hmac {
    mbedtls_md_context_t context;
    Hmac(){mbedtls_md_init(&context);}~Hmac(){mbedtls_md_free(&context);}
    bool begin(const uint8_t *key,size_t n){const auto *info=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);return info&&mbedtls_md_setup(&context,info,1)==0&&mbedtls_md_hmac_starts(&context,key,n)==0;}
    bool digest(const uint8_t *data,size_t n,uint8_t *out){return mbedtls_md_hmac_reset(&context)==0&&mbedtls_md_hmac_update(&context,data,n)==0&&mbedtls_md_hmac_finish(&context,out)==0;}
};
void run(void*) {
    for(;;) {
        ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
        Input input;uint32_t id=0;
        xSemaphoreTake(mutex,portMAX_DELAY);
        if(worker.state!=AuthHashState::Pending){xSemaphoreGive(mutex);continue;}
        input=worker.input;clearAuthBytes(&worker.input,sizeof(worker.input));id=worker.id;++worker.started;
        xSemaphoreGive(mutex);
        const uint64_t started=esp_timer_get_time();uint64_t maxBatch=0;bool ok=false,cancelled=false;AuthPbkdf2 derivation;
        {
            Hmac hmac;ok=hmac.begin(input.password,input.length);
            clearAuthBytes(input.password,sizeof(input.password));input.length=0;
            if(ok)ok=derivation.begin(hmac,input.salt);
            clearAuthBytes(input.salt,sizeof(input.salt));
            while(ok&&!derivation.complete()) {
                xSemaphoreTake(mutex,portMAX_DELAY);cancelled=worker.cancelled||worker.id!=id||cancelledId.load()==id;xSemaphoreGive(mutex);
                if(cancelled)break;
                const uint64_t begin=esp_timer_get_time();ok=derivation.step(hmac,BATCH_ROUNDS);
                const uint64_t duration=esp_timer_get_time()-begin;if(duration>maxBatch)maxBatch=duration;
                // The worker never holds our mailbox mutex during crypto or a yield.
                // Let core-0 idle/network tasks run, including task-watchdog servicing.
                if(ok&&!derivation.complete())vTaskDelay(1);
            }
        }
        const uint64_t elapsed=esp_timer_get_time()-started;
        clearAuthBytes(&input,sizeof(input));
        xSemaphoreTake(mutex,portMAX_DELAY);
        cancelled=cancelled||worker.cancelled||worker.id!=id||cancelledId.load()==id;
        worker.lastUs=elapsed;if(elapsed>worker.maxUs)worker.maxUs=elapsed;if(maxBatch>worker.maxBatchUs)worker.maxBatchUs=maxBatch;
        worker.finishedAtMs=uint64_t(esp_timer_get_time())/1000;
        if(cancelled){++worker.cancelledCount;worker.state=AuthHashState::Idle;}
        else if(ok&&derivation.complete()){memcpy(worker.result,derivation.output,sizeof(worker.result));++worker.completed;worker.state=AuthHashState::Complete;}
        else {++worker.failed;worker.state=AuthHashState::Failed;}
        derivation.clear();xSemaphoreGive(mutex);
    }
}
bool ensureWorker() {
    if(task)return true;
    mutex=xSemaphoreCreateMutex();if(!mutex)return false;
    // ESP32-S3 loop runs on core 1. Crypto is isolated on core 0 at priority 1.
    if(xTaskCreatePinnedToCore(run,"auth_crypto",WORKER_STACK_BYTES,nullptr,1,&task,0)!=pdPASS){vSemaphoreDelete(mutex);mutex=nullptr;task=nullptr;return false;}
    return true;
}
}
AuthHashAdmission submitAuthHash(const uint8_t *password,size_t length,const uint8_t salt[AUTH_SALT_BYTES],uint32_t &id) {
    id=0;if(!password||!salt||length>AUTH_PASSWORD_BYTES||!ensureWorker())return AuthHashAdmission::NoMemory;
    if(xSemaphoreTake(mutex,0)!=pdTRUE)return AuthHashAdmission::Busy;
    if(worker.state!=AuthHashState::Pending&&cancelledId.load()==worker.id){clearAuthBytes(worker.result,sizeof(worker.result));worker.state=AuthHashState::Idle;}
    if(worker.state!=AuthHashState::Idle){xSemaphoreGive(mutex);return AuthHashAdmission::Busy;}
    clearAuthBytes(worker.result,sizeof(worker.result));worker.input.length=length;memcpy(worker.input.password,password,length);memcpy(worker.input.salt,salt,AUTH_SALT_BYTES);
    if(!++worker.id)++worker.id;
    id=worker.id;cancelledId.store(0);worker.cancelled=false;worker.finishedAtMs=0;worker.state=AuthHashState::Pending;
    xSemaphoreGive(mutex);xTaskNotifyGive(task);return AuthHashAdmission::Accepted;
}
AuthHashState authHashState(uint32_t id,uint8_t *result,uint64_t *finishedAtMs) {
    if(!mutex||!id)return AuthHashState::Idle;
    if(xSemaphoreTake(mutex,0)!=pdTRUE)return AuthHashState::Pending;
    const auto state=id==worker.id&&cancelledId.load()!=id?worker.state:AuthHashState::Idle;
    if(state==AuthHashState::Complete&&result)memcpy(result,worker.result,AUTH_HASH_BYTES);
    if(finishedAtMs)*finishedAtMs=id==worker.id?worker.finishedAtMs:0;
    xSemaphoreGive(mutex);return state;
}
void discardAuthHash(uint32_t id) {
    if(!mutex||!id)return;
    cancelledId.store(id);
    // The atomic cancellation survives mailbox contention; the worker observes it
    // before its next batch or publication. The owner loop never waits for crypto.
    if(xSemaphoreTake(mutex,0)!=pdTRUE)return;
    if(id==worker.id){worker.cancelled=true;clearAuthBytes(&worker.input,sizeof(worker.input));clearAuthBytes(worker.result,sizeof(worker.result));if(worker.state!=AuthHashState::Pending)worker.state=AuthHashState::Idle;}
    xSemaphoreGive(mutex);
}
void appendAuthWorkerDiagnostics(JsonObject out) {
    out["created"]=task!=nullptr;out["sample_available"]=true;
    if(mutex&&xSemaphoreTake(mutex,0)!=pdTRUE){out["sample_available"]=false;return;}
    // Copy POD only while locked; JSON allocation happens after releasing it.
    const auto state=worker.state;const uint64_t started=worker.started,completed=worker.completed,failed=worker.failed,cancelled=worker.cancelledCount,last=worker.lastUs,maximum=worker.maxUs,batch=worker.maxBatchUs;
    if(mutex)xSemaphoreGive(mutex);
    out["busy"]=state==AuthHashState::Pending;out["state"]=state==AuthHashState::Idle?"IDLE":state==AuthHashState::Pending?"HASHING":state==AuthHashState::Complete?"RESULT_READY":"FAILED";
    out["started"]=started;out["completed"]=completed;out["failed"]=failed;out["cancelled"]=cancelled;
    out["last_duration_us"]=last;out["max_duration_us"]=maximum;out["max_batch_us"]=batch;out["iterations"]=AUTH_PBKDF2_ITERATIONS;out["batch_rounds"]=BATCH_ROUNDS;
    out["stack_bytes"]=WORKER_STACK_BYTES;out["core"]=0;
    if(task)out["stack_min_free_bytes"]=uxTaskGetStackHighWaterMark(task);else out["stack_min_free_bytes"]=nullptr;
}
}
