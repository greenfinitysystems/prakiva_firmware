#pragma once
#include <esp_heap_caps.h>
#include <memory>
#include <new>
#include <utility>

namespace prakiva {
// Bulk application state only: never use for ISR/cache-disabled data or task stacks.
// No internal-RAM fallback: a failed allocation must be handled by the owner.
template<class T> struct PsramDeleter {
    void operator()(T *object) const noexcept {
        if (object) { object->~T(); heap_caps_free(object); }
    }
};
template<class T> using PsramObject = std::unique_ptr<T, PsramDeleter<T>>;
template<class T, class... Args> PsramObject<T> makePsramObject(Args&&... args) {
    void *memory = heap_caps_malloc(sizeof(T), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    return PsramObject<T>(memory ? new (memory) T(std::forward<Args>(args)...) : nullptr);
}
}
