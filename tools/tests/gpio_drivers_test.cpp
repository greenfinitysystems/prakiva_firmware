#ifdef NDEBUG
#undef NDEBUG
#endif
#include <Arduino.h>
#include <ArduinoJson.h>
#include <cassert>
#include <vector>
#include "components/core/prakiva_component_configuration.h"
#include "components/drivers/prakiva_binary_actuator_driver.h"
#include "components/drivers/prakiva_pwm_actuator_driver.h"
#include "components/drivers/prakiva_gpio_sensor_driver.h"
using namespace prakiva;
static int level=0,adc=2048,mode=-1;static unsigned frequency=0,duty=0;
static std::vector<int> writes;
void pinMode(int,int value){mode=value;}
int gpio_set_level(int,unsigned value){assert(mode!=OUTPUT);level=value;writes.push_back(value);return 0;}
void digitalWrite(int,int value){assert(mode==OUTPUT);level=value;writes.push_back(value);}
int digitalRead(int){return level;}int analogRead(int){return adc;}
void analogWrite(int,uint32_t value){duty=value;}void analogWriteResolution(int,int){}void analogWriteFrequency(int,unsigned value){frequency=value;}
namespace prakiva {bool getCurrentUnixTime(uint32_t &value){value=1800000000;return true;}}
int main(){
 JsonDocument product;auto resource=product["resources"].to<JsonArray>().add<JsonObject>();resource["id"]="gpio_16";resource["type"]="gpio";resource["gpio"]=16;resource["direction"]="output";
 auto definition=product["components"].to<JsonArray>().add<JsonObject>();definition["resources"]["output"]="gpio_16";definition["safe_value"]=1;definition["settings"]["active_low"]=true;
 ComponentConfiguration setup{definition,product["resources"].as<JsonArrayConst>(),product["components"].as<JsonArrayConst>()};
 BinaryActuatorDriver binary;assert(binary.configure(setup));assert(binary.begin());assert(writes.size()==2&&writes[0]==LOW&&writes[1]==LOW);
 NumericValue value;value.valueType=ValueType::UInt32;value.numericValue="0";assert(binary.set(value)&&level==HIGH);binary.retire(true);assert(!binary.set(value));assert(binary.setSafeState()&&level==LOW);
 definition["min"]=-10;definition["max"]=10;definition["safe_value"]=0.123456789123;definition["settings"]["frequency_hz"]=1000;
 PwmActuatorDriver pwm;assert(pwm.configure(setup)&&pwm.begin());assert(frequency==1000);pwm.retire(true);assert(pwm.setSafeState());value.valueType=ValueType::Float64;value.numericValue="10";assert(!pwm.set(value));pwm.retire(false);assert(pwm.set(value)&&duty==255);
 resource["direction"]="input";definition["resources"].remove("output");definition["resources"]["data"]="gpio_16";definition["settings"]["pull"]="up";
 GpioSensorDriver digital(false);assert(digital.configure(setup)&&digital.begin());assert(mode==INPUT_PULLUP);level=LOW;SensorValue reading;assert(digital.get(reading)&&reading.valid&&reading.value.numericValue.toDouble()==1);
 definition["settings"]["scale"]=0.5;definition["settings"]["offset"]=10;GpioSensorDriver analog(true);assert(analog.configure(setup)&&analog.begin());assert(analog.get(reading)&&reading.value.numericValue.toDouble()==1034&&reading.timestamp==1800000000);
 puts("GPIO drivers passed: safe-first polarity, retirement, fractional PWM safe values, scaling, digital pull/inversion and ADC acquisition.");
}
