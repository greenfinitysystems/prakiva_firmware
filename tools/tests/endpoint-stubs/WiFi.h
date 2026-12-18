#pragma once
constexpr int WL_CONNECTED=3;
struct HostWiFi {int state=WL_CONNECTED;int status()const{return state;}};
inline HostWiFi WiFi;
