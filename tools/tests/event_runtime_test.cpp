#ifdef NDEBUG
#undef NDEBUG
#endif
#include <Arduino.h>
#include <cassert>
#include "scripting/prakiva_events.h"
HostSerial Serial;
static bool failAllocation=false;
namespace prakiva {
struct Allocator:ArduinoJson::Allocator {void *allocate(size_t n)override{return failAllocation?nullptr:malloc(n);}void *reallocate(void *p,size_t n)override{return failAllocation?nullptr:realloc(p,n);}void deallocate(void *p)override{free(p);}};
ArduinoJson::Allocator *psramJsonAllocator(){static Allocator a;return &a;}
}
int main(){using namespace prakiva;
    JsonDocument config,product,image;std::string error;
    assert(!deserializeJson(product,R"({"components":[{"id":"temperature","component_type":"sensor"}]})"));
    assert(!deserializeJson(config,R"({"events":{
      "warm":{"kind":"threshold","source":{"kind":"sensor","id":"temperature","field":"value"},"condition":"above","threshold":26,"rearm":25.5,"fire_initial":true},
      "cold":{"kind":"threshold","source":{"kind":"sensor","id":"temperature","field":"value"},"condition":"below","threshold":24,"rearm":24.5,"fire_initial":false},
      "request":{"kind":"in_received","endpoint_id":"button"},
      "cadence":{"kind":"cycles","every":3},
      "noon":{"kind":"schedule","minute_of_day":720,"weekdays":[1]}
    },"user_resources":{"button":{"direction":"in"}}})"));
    EventRuntime runtime;assert(runtime.prepare(config.as<JsonObjectConst>(),product.as<JsonObjectConst>(),error));
    EventRuntime fault;assert(fault.prepare(config.as<JsonObjectConst>(),product.as<JsonObjectConst>(),error));
    image["sensors"]["temperature"]["value"]=27;image["sensors"]["temperature"]["valid"]=true;
    failAllocation=true;fault.evaluate(image);assert(image["events"]["warm"]["flag"]==false&&image["events"]["warm"]["valid"]==false);
    failAllocation=false;fault.evaluate(image);assert(image["events"]["warm"]["flag"]==true); // Failed publication did not consume the edge.
    auto run=[&](double n,bool valid=true){image.clear();image["sensors"]["temperature"]["value"]=n;image["sensors"]["temperature"]["valid"]=valid;runtime.evaluate(image);};
    run(27);assert(image["events"]["warm"]["flag"]==true);
    run(27);assert(image["events"]["warm"]["flag"]==false);
    run(25.8);assert(image["events"]["warm"]["flag"]==false&&image["events"]["cadence"]["flag"]==true);
    run(25.5,false);assert(image["events"]["warm"]["valid"]==false);
    run(27);assert(image["events"]["warm"]["flag"]==false); // Invalid source did not rearm.
    run(25.5);run(26);assert(image["events"]["warm"]["flag"]==false);run(26.1);assert(image["events"]["warm"]["flag"]==true);
    run(23);assert(image["events"]["cold"]["flag"]==true);run(23);assert(image["events"]["cold"]["flag"]==false);
    EventRuntime initial;assert(initial.prepare(config.as<JsonObjectConst>(),product.as<JsonObjectConst>(),error));
    image["sensors"]["temperature"]["value"]=23;initial.evaluate(image);assert(image["events"]["cold"]["flag"]==false);
    // Same payload, distinct accepted calls: one pulse per sampled sequence change.
    image["status"]["endpoints"]["button"]["sequence"]=2;image["resources"]["button"]["value"]=true;
    runtime.evaluate(image);assert(image["events"]["request"]["flag"]==true);
    runtime.evaluate(image);assert(image["events"]["request"]["flag"]==false);
    image["status"]["endpoints"]["button"]["sequence"]=3;runtime.evaluate(image);assert(image["events"]["request"]["flag"]==true);
    // Consumers cannot mutate runtime flags through a copied response.
    JsonDocument consumer;consumer.set(image);consumer["events"]["request"]["flag"]=false;assert(image["events"]["request"]["flag"]==true);
    // Unrelated Apply preserves armed state and IN admission baseline.
    EventRuntime replacement;assert(replacement.prepare(config.as<JsonObjectConst>(),product.as<JsonObjectConst>(),error));assert(replacement.retainUnchanged(runtime));
    replacement.evaluate(image);assert(image["events"]["request"]["flag"]==false);
    EventRuntime empty,newIncoming;JsonDocument emptyConfig;assert(empty.prepare(emptyConfig.as<JsonObjectConst>(),product.as<JsonObjectConst>(),error));
    assert(newIncoming.prepare(config.as<JsonObjectConst>(),product.as<JsonObjectConst>(),error));assert(newIncoming.retainUnchanged(empty,image.as<JsonObjectConst>()));newIncoming.evaluate(image);assert(image["events"]["request"]["flag"]==false); // Creating an event does not replay cached historical calls.
    // Schedule starts with a baseline, fires once in the due minute, no backwards replay.
    image["clock"]["valid"]=true;image["clock"]["unix"]=6000;image["clock"]["hour"]=11;image["clock"]["minute"]=59;image["clock"]["weekday"]=1;runtime.evaluate(image);
    image["clock"]["unix"]=6060;image["clock"]["hour"]=12;image["clock"]["minute"]=0;runtime.evaluate(image);assert(image["events"]["noon"]["flag"]==true);
    runtime.evaluate(image);assert(image["events"]["noon"]["flag"]==false);
    image["clock"]["unix"]=6000;runtime.evaluate(image);image["clock"]["unix"]=6060;runtime.evaluate(image);assert(image["events"]["noon"]["flag"]==false);
    config["events"]["duplicate"].set(config["events"]["request"]);EventRuntime invalid;assert(!invalid.prepare(config.as<JsonObjectConst>(),product.as<JsonObjectConst>(),error));config["events"].remove("duplicate");
    config["events"]["warm"]["rearm"]=27;assert(!invalid.prepare(config.as<JsonObjectConst>(),product.as<JsonObjectConst>(),error));config["events"]["warm"]["rearm"]=25.5;
    config["events"]["warm"]["source"]["id"]="missing";assert(!invalid.prepare(config.as<JsonObjectConst>(),product.as<JsonObjectConst>(),error));
    // Calendar rows AND their fields, OR their matches, clamp only when requested.
    JsonDocument calendar;assert(!deserializeJson(calendar,R"({"events":{"monthly":{"kind":"schedule","conditions":[{"minute":0,"hour":12,"day_of_month":31,"clamp_to_month_end":true},{"minute":0,"hour":12,"day_of_week":1}]} ,"strict":{"kind":"schedule","conditions":[{"minute":0,"hour":12,"day_of_month":31}]},"hourly":{"kind":"schedule","conditions":[{"minute":0}]}},"functions":{"ready":{"returns":{"ok":"bool"}}}})"));
    calendar["events"]["condition"]["kind"]="function";calendar["events"]["condition"]["source"]["kind"]="function";calendar["events"]["condition"]["source"]["id"]="ready";calendar["events"]["condition"]["source"]["field"]="ok";
    auto date=[&](unsigned year,unsigned month,unsigned day,bool due,bool strict,unsigned weekday=2){
        EventRuntime rt;assert(rt.prepare(calendar.as<JsonObjectConst>(),product.as<JsonObjectConst>(),error));
        image.clear();image["clock"]["valid"]=true;image["clock"]["unix"]=6000;image["clock"]["year"]=year;image["clock"]["month"]=month;image["clock"]["day"]=day;image["clock"]["weekday"]=weekday;image["clock"]["hour"]=11;image["clock"]["minute"]=59;rt.evaluate(image);
        image["clock"]["unix"]=6060;image["clock"]["hour"]=12;image["clock"]["minute"]=0;image["functions"]["ready"]["ok"]=true;rt.evaluate(image);
        assert(image["events"]["monthly"]["flag"].as<bool>()==due);assert(image["events"]["strict"]["flag"].as<bool>()==strict);assert(image["events"]["hourly"]["flag"]==true);assert(image["events"]["condition"]["flag"]==true);
        rt.evaluate(image);assert(image["events"]["monthly"]["flag"]==false);assert(image["events"]["condition"]["flag"]==true); // Boolean condition intentionally repeats each CC.
        image["functions"]["ready"]["ok"]=false;rt.evaluate(image);assert(image["events"]["condition"]["flag"]==false&&image["events"]["condition"]["valid"]==true);
        image["functions"]["ready"].clear();rt.evaluate(image);assert(image["events"]["condition"]["valid"]==false);
        image["functions"]["ready"]["ok"]=1;rt.evaluate(image);assert(image["events"]["condition"]["valid"]==false);
    };
    date(2025,2,28,true,false);date(2024,2,29,true,false);date(2100,2,28,true,false);date(2000,2,29,true,false);date(2024,2,28,false,false);date(2026,4,30,true,false);date(2026,1,31,true,true);date(2026,1,30,false,false);date(2026,1,26,true,false,1);date(2026,8,31,true,true,1);
    EventRuntime checked;auto rows=calendar["events"]["monthly"]["conditions"].as<JsonArray>();rows[0]["day_of_week"]=1;assert(!checked.prepare(calendar.as<JsonObjectConst>(),product.as<JsonObjectConst>(),error));rows[0].remove("day_of_week");
    rows[0]["minute"]=60;assert(!checked.prepare(calendar.as<JsonObjectConst>(),product.as<JsonObjectConst>(),error));rows[0]["minute"]=0;
    rows[0]["day_of_month"]=0;assert(!checked.prepare(calendar.as<JsonObjectConst>(),product.as<JsonObjectConst>(),error));rows[0]["day_of_month"]=31;
    rows[0]["clamp_to_month_end"]=1;assert(!checked.prepare(calendar.as<JsonObjectConst>(),product.as<JsonObjectConst>(),error));rows[0]["clamp_to_month_end"]=true;
    calendar["functions"]["ready"]["returns"]["ok"]="float";assert(!checked.prepare(calendar.as<JsonObjectConst>(),product.as<JsonObjectConst>(),error));
    puts("Event runtime passed: strict declarations, sampled edges, hysteresis, startup, invalid readings, IN coalescing, shared flags, retained state, cycle and calendar events.");
}
