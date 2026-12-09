#ifdef NDEBUG
#undef NDEBUG
#endif
#include <Arduino.h>
#include <Preferences.h>
#include <freertos/task.h>
#include <freertos/semphr.h>
#include <mbedtls/pkcs5.h>
#include <cassert>
#include <thread>
#include <condition_variable>
#include <chrono>
#include <atomic>
#include "core/prakiva_config.h"
#include "core/prakiva_auth_worker.h"
#include "core/prakiva_system_diagnostics.h"
HostSerial Serial;std::atomic_bool hostCryptoFail{false},pauseWorker{false};
static std::atomic<uint64_t> offsetUs{10000000};static auto epoch=std::chrono::steady_clock::now();
static std::atomic<unsigned> yields{0};static bool failTask=false;static unsigned syncHashes=0;
static std::thread::id owner=std::this_thread::get_id();static SemaphoreHandle_t lastMutex=nullptr;
struct HostAuthTask {std::mutex mutex;std::condition_variable cv;unsigned notifications=0;bool stop=false;std::thread thread;} hostTask;
struct Stop{};
int64_t esp_timer_get_time(){return offsetUs.load()+std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-epoch).count();}
uint32_t millis(){return uint32_t(esp_timer_get_time()/1000);}
void esp_fill_random(void *out,size_t n){assert(std::this_thread::get_id()==owner);static unsigned counter=0;auto p=static_cast<uint8_t*>(out);for(size_t i=0;i<n;++i)p[i]=uint8_t(++counter);}
SemaphoreHandle_t xSemaphoreCreateMutex(){lastMutex=new std::mutex;return lastMutex;}
int xSemaphoreTake(SemaphoreHandle_t mutex,uint32_t wait){if(!wait)return mutex->try_lock()?pdTRUE:0;mutex->lock();return pdTRUE;}
void xSemaphoreGive(SemaphoreHandle_t mutex){mutex->unlock();}
void vSemaphoreDelete(SemaphoreHandle_t mutex){delete mutex;lastMutex=nullptr;}
int xTaskCreatePinnedToCore(void(*fn)(void*),const char*,uint32_t stack,void *context,int priority,TaskHandle_t *task,int core){assert(stack==4096&&priority==1&&core==0);if(failTask)return 0;*task=&hostTask;hostTask.thread=std::thread([=]{try{fn(context);}catch(const Stop&) {}});return pdPASS;}
void xTaskNotifyGive(TaskHandle_t task){std::lock_guard<std::mutex> lock(task->mutex);++task->notifications;task->cv.notify_one();}
uint32_t ulTaskNotifyTake(int,uint32_t){std::unique_lock<std::mutex> lock(hostTask.mutex);hostTask.cv.wait(lock,[]{return hostTask.stop||hostTask.notifications;});if(hostTask.stop)throw Stop{};hostTask.notifications=0;return 1;}
void vTaskDelay(uint32_t){++yields;do{std::this_thread::sleep_for(std::chrono::microseconds(100));}while(pauseWorker);}
uint32_t uxTaskGetStackHighWaterMark(TaskHandle_t){return 3000;}
namespace prakiva {
ScopedNetworkTiming::ScopedNetworkTiming(NetworkPhase p):phase(p),started(esp_timer_get_time()){assert(std::this_thread::get_id()==owner);++syncHashes;}
ScopedNetworkTiming::~ScopedNetworkTiming(){}
}
static void advance(uint64_t ms){offsetUs+=ms*1000;}
static void ready(uint32_t id){auto end=std::chrono::steady_clock::now()+std::chrono::seconds(20);while(prakiva::authHashState(id)==prakiva::AuthHashState::Pending){assert(std::chrono::steady_clock::now()<end);std::this_thread::sleep_for(std::chrono::milliseconds(1));}}
static prakiva::AsyncAuthenticationResult finish(const String &ticket,String &user,unsigned *beats=nullptr){auto end=std::chrono::steady_clock::now()+std::chrono::seconds(20);for(;;){auto state=prakiva::pollOwnerAuthentication(ticket,user);if(state!=prakiva::AsyncAuthenticationResult::Pending)return state;if(beats)++*beats;assert(std::chrono::steady_clock::now()<end);std::this_thread::sleep_for(std::chrono::milliseconds(1));}}
static void seed(const char *password){uint8_t salt[16];for(size_t i=0;i<16;++i)salt[i]=uint8_t(i);uint8_t digest[32];assert(!mbedtls_pkcs5_pbkdf2_hmac_ext(MBEDTLS_MD_SHA256,reinterpret_cast<const uint8_t*>(password),strlen(password),salt,16,100000,32,digest));std::vector<uint8_t> record(salt,salt+16);record.insert(record.end(),digest,digest+32);authPreferences["prakiva/owner_cred"]=record;authPreferences["prakiva/owner_id"]={'o','w','n','e','r'};authPreferences["prakiva/setup_state"]={1};}
int main(){using namespace prakiva;
    String ticket,user;assert(beginOwnerAuthentication("owner","correct horse",ticket)==AsyncAuthenticationResult::NotReady);
    seed("correct horse");assert(beginConfig());assert(beginOwnerAuthentication("owner","short",ticket)==AsyncAuthenticationResult::InvalidCredentials);
    failTask=true;assert(beginOwnerAuthentication("owner","correct horse",ticket)==AsyncAuthenticationResult::NoMemory);assert(!hostTask.thread.joinable());failTask=false;
    const String oldSession=createOwnerSession();assert(oldSession.length()==64);
    assert(beginOwnerAuthentication("owner","correct horse",ticket)==AsyncAuthenticationResult::Pending&&ticket.length()==32);
    String duplicate;assert(beginOwnerAuthentication("owner","correct horse",duplicate)==AsyncAuthenticationResult::Busy);
    assert(pollOwnerAuthentication("00000000000000000000000000000000",user)==AsyncAuthenticationResult::Expired);
    unsigned beats=0;assert(finish(ticket,user,&beats)==AsyncAuthenticationResult::Success&&user=="owner"&&beats>0&&yields>0&&syncHashes==0);
    assert(isOwnerSessionValid(oldSession));const String session=createOwnerSession();assert(session!=oldSession&&!isOwnerSessionValid(oldSession)&&isOwnerSessionValid(session));
    assert(pollOwnerAuthentication(ticket,user)==AsyncAuthenticationResult::Expired); // A result can issue a session only once.
    advance(2000);assert(beginOwnerAuthentication("owner","incorrect password",ticket)==AsyncAuthenticationResult::Pending);assert(finish(ticket,user)==AsyncAuthenticationResult::InvalidCredentials&&isOwnerSessionValid(session));
    advance(2000);assert(beginOwnerAuthentication("other","correct horse",ticket)==AsyncAuthenticationResult::Pending);assert(finish(ticket,user)==AsyncAuthenticationResult::InvalidCredentials);
    // Neither the worker nor polling creates sessions or runs the synchronous verifier.
    assert(syncHashes==0);
    hostCryptoFail=true;advance(2000);assert(beginOwnerAuthentication("owner","correct horse",ticket)==AsyncAuthenticationResult::Pending);assert(finish(ticket,user)==AsyncAuthenticationResult::CryptoFailure);hostCryptoFail=false;
    // Epoch/session revocation cancels pending work and prevents stale success.
    pauseWorker=true;advance(2000);assert(beginOwnerAuthentication("owner","correct horse",ticket)==AsyncAuthenticationResult::Pending);invalidateOwnerSession();pauseWorker=false;assert(pollOwnerAuthentication(ticket,user)==AsyncAuthenticationResult::Expired&&!isOwnerSessionValid(session));std::this_thread::sleep_for(std::chrono::milliseconds(20));
    // Ready results expire independently of polling. No abandoned permanent job slot.
    uint8_t salt[16]={},result[32]={};uint32_t id=0;advance(2000);
    auto admission=submitAuthHash(reinterpret_cast<const uint8_t*>("correct horse"),13,salt,id);if(admission==AuthHashAdmission::Busy){std::this_thread::sleep_for(std::chrono::milliseconds(100));admission=submitAuthHash(reinterpret_cast<const uint8_t*>("correct horse"),13,salt,id);}assert(admission==AuthHashAdmission::Accepted);ready(id);assert(authHashState(id,result)==AuthHashState::Complete);
    uint8_t reference[32];assert(!mbedtls_pkcs5_pbkdf2_hmac_ext(MBEDTLS_MD_SHA256,reinterpret_cast<const uint8_t*>("correct horse"),13,salt,16,100000,32,reference));assert(!memcmp(result,reference,32));
    // A busy mailbox cannot lose a cancellation request.
    lastMutex->lock();discardAuthHash(id);lastMutex->unlock();assert(authHashState(id)==AuthHashState::Idle);
    advance(2000);assert(beginOwnerAuthentication("owner","correct horse",ticket)==AsyncAuthenticationResult::Pending);
    auto end=std::chrono::steady_clock::now()+std::chrono::seconds(20);JsonDocument diagnostics;
    do{appendAuthWorkerDiagnostics(diagnostics.to<JsonObject>());if(diagnostics["state"]=="RESULT_READY")break;assert(std::chrono::steady_clock::now()<end);std::this_thread::sleep_for(std::chrono::milliseconds(1));}while(true);
    advance(11000);updateOwnerAuthentication();assert(pollOwnerAuthentication(ticket,user)==AsyncAuthenticationResult::Expired);
    // Actual password replacement invalidates an earlier job, preserving old record format.
    pauseWorker=true;advance(2000);assert(beginOwnerAuthentication("owner","correct horse",ticket)==AsyncAuthenticationResult::Pending);const String admin=createOwnerSession();
    assert(changeOwnerPassword(admin,"correct horse","replacement pass")==PasswordChangeResult::Success&&!isOwnerSessionValid(admin));pauseWorker=false;assert(pollOwnerAuthentication(ticket,user)==AsyncAuthenticationResult::Expired);std::this_thread::sleep_for(std::chrono::milliseconds(50));
    advance(2000);assert(beginOwnerAuthentication("owner","replacement pass",ticket)==AsyncAuthenticationResult::Pending);assert(finish(ticket,user)==AsyncAuthenticationResult::Success);
    const String next=createOwnerSession();authPreferenceWriteFail=true;assert(changeOwnerPassword(next,"replacement pass","another replacement")==PasswordChangeResult::StorageFailure&&!isOwnerSessionValid(next));authPreferenceWriteFail=false;
    auto saved=authPreferences["prakiva/owner_cred"];authPreferences["prakiva/owner_cred"]={1,2,3};advance(2000);assert(beginOwnerAuthentication("owner","replacement pass",ticket)==AsyncAuthenticationResult::StorageFailure);authPreferences["prakiva/owner_cred"]=saved;
    authPreferenceOpenFail=true;assert(beginOwnerAuthentication("owner","replacement pass",ticket)==AsyncAuthenticationResult::StorageFailure);authPreferenceOpenFail=false;
    // An uncollected running job also expires by its admission deadline.
    pauseWorker=true;advance(2000);assert(beginOwnerAuthentication("owner","replacement pass",ticket)==AsyncAuthenticationResult::Pending);advance(61000);updateOwnerAuthentication();pauseWorker=false;assert(pollOwnerAuthentication(ticket,user)==AsyncAuthenticationResult::Expired);std::this_thread::sleep_for(std::chrono::milliseconds(50));
    appendAuthWorkerDiagnostics(diagnostics.to<JsonObject>());assert(diagnostics["iterations"]==100000&&diagnostics["stack_bytes"]==4096&&diagnostics["completed"].as<unsigned>()>=5);
    {std::lock_guard<std::mutex> lock(hostTask.mutex);hostTask.stop=true;hostTask.cv.notify_one();}hostTask.thread.join();
    AuthPbkdf2 clear;clear.rounds=42;clear.output[0]=123;clear.clear();assert(clear.rounds==0&&clear.output[0]==0);
    puts("Async auth passed: real Windows PBKDF2 equality at 100000 rounds, separate yielding worker, responsive owner polling, bounded admission, errors, one-use tickets, expiry, revocation/password-generation guards, durable verifier compatibility and cancellation under mailbox contention.");
}
