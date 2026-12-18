#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <vector>
#include "components/drivers/prakiva_dht11_sensor_driver.h"
#include "components/core/prakiva_component_configuration.h"
HostSerial Serial;
struct Segment{uint32_t end;int level;};
static std::vector<Segment> waveform;
static uint64_t nowUs=0,responseStart=0,maskedStart=0,maxMasked=0;
static bool masked=false;static unsigned starts=0;
uint32_t millis(){return uint32_t(nowUs/1000);}
int64_t esp_timer_get_time(){return nowUs++;}
void delay(uint32_t ms){assert(!masked);nowUs+=uint64_t(ms)*1000;}
void delayMicroseconds(uint32_t us){nowUs+=us;}
void noInterrupts(){assert(!masked);masked=true;maskedStart=nowUs;}
void interrupts(){assert(masked);const auto duration=nowUs-maskedStart;if(duration>maxMasked)maxMasked=duration;assert(duration<=8100);masked=false;}
void pinMode(int,int mode){if(mode==INPUT_PULLUP)responseStart=nowUs;}
void digitalWrite(int,int){assert(!masked);++starts;}
int digitalRead(int){const auto elapsed=nowUs-responseStart;for(const auto &segment:waveform)if(elapsed<segment.end)return segment.level;return waveform.empty()?HIGH:waveform.back().level;}
namespace prakiva {bool getCurrentUnixTime(uint32_t &now){now=1800000000+millis()/1000;return true;}}
void frame(uint8_t checksum=79,unsigned low=50,unsigned zero=28,unsigned one=70){
 waveform.clear();uint32_t end=0;
 auto add=[&](unsigned duration,int level){end+=duration;waveform.push_back({end,level});};
 add(20,HIGH);add(80,LOW);add(80,HIGH);
 const uint8_t bytes[]={55,0,24,0,checksum};
 for(auto byte:bytes)for(int bit=7;bit>=0;--bit){add(low,LOW);add(byte&(1<<bit)?one:zero,HIGH);}
 add(50,LOW);add(10000,HIGH);
}
int main(){using namespace prakiva;
 JsonDocument config;auto resources=config["resources"].to<JsonArray>();auto wire=resources.add<JsonObject>();wire["id"]="wire";wire["type"]="gpio";wire["direction"]="input";wire["gpio"]=15;
 auto declarations=config["components"].to<JsonArray>();auto tdef=declarations.add<JsonObject>();tdef["driver"]="Dht11TemperatureDriver";tdef["component_type"]="sensor";tdef["resources"]["data"]="wire";
 auto hdef=declarations.add<JsonObject>();hdef.set(tdef);hdef["driver"]="Dht11HumidityDriver";
 Dht11SensorDriver temperature(false),humidity(true);
 hdef["resources"]["data"]="other_wire";assert(!temperature.configure({tdef,resources,declarations}));
 hdef["resources"]["data"]="wire";hdef["driver"]="Ds18b20SensorDriver";assert(!temperature.configure({tdef,resources,declarations}));
 hdef["driver"]="Dht11HumidityDriver";assert(temperature.configure({tdef,resources,declarations})&&humidity.configure({hdef,resources,declarations}));assert(temperature.begin()&&humidity.begin());
 SensorValue t,h;frame();assert(temperature.get(t)&&t.valid&&t.value.numericValue.toDouble()==24);
 assert(humidity.get(h)&&h.valid&&h.value.numericValue.toDouble()==55&&starts==1&&!masked);
 auto attempt=[&](bool expected){nowUs+=2300000;const auto before=starts;assert(temperature.get(t)&&t.valid==expected&&!masked);assert(humidity.get(h)&&h.valid==expected&&starts==before+1&&!masked);};
 // The response LOW may have only a few microseconds left when capture starts.
 // A minimum remaining-width rule incorrectly rejected this valid frame.
 frame();for(size_t i=1;i<waveform.size();++i)waveform[i].end-=40;attempt(true);
 waveform.clear();attempt(false); // Disconnected / stuck HIGH.
 waveform={{1000000,LOW}};attempt(false); // Stuck LOW.
 // Every data-pulse position can become stuck: abort on that first timeout,
 // never continue collecting dozens of timed-out pulses with interrupts off.
 for(unsigned pulse=0;pulse<80;++pulse){frame();waveform.resize(4+pulse);waveform.back().end+=1000000;attempt(false);}
 frame(78);attempt(false); // Bad checksum.
 frame(79,120,130,130);attempt(false); // Individual pulses fit, full frame exceeds deadline.
 frame();attempt(true); // Both logical sensors recover without a reboot.
 nowUs=(uint64_t(1)<<32)-22500;frame();assert(temperature.get(t)&&t.valid&&!masked); // Microsecond rollover during capture.
 printf("DHT11 fault containment passed: short response tail, shared cache, missing/stuck lines, all 80 stuck data pulses, checksum, frame deadline, recovery and timer rollover; max interrupts-off=%llu us.\n",(unsigned long long)maxMasked);
}
