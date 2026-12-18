#include "core/prakiva_recovery.h"
#include "core/prakiva_log.h"
#include "core/prakiva_psram_allocator.h"
#include "core/prakiva_wifi.h"
#include <Arduino.h>
#include <WiFi.h>
#include <WiFiUdp.h>
#include <WebServer.h>
#include <esp_heap_caps.h>
#include "product/prakiva_resource_manager.h"
#include "product/prakiva_endpoint_contract.h"
#include <Preferences.h>
#include "core/prakiva_identity.h"
#include "core/prakiva_protocol.h"
#include "core/prakiva_indicator.h"
#include "core/prakiva_ota.h"
#include "core/prakiva_config.h"
#include "core/prakiva_system_diagnostics.h"
#include <esp_timer.h>

namespace prakiva
{
    namespace
    {
        constexpr char WIFI_NS[] = "prakwifi";
        constexpr char TYPE_KEY[] = "type";
        constexpr char SSID_KEY[] = "ssid";
        constexpr char PASS_KEY[] = "password";
        constexpr char FACTORY_SSID[] = "Prakiva WiFi";
        // DEVELOPMENT DEFAULT ONLY. Production firmware must provision a unique per-device password.
        constexpr char FACTORY_PASSWORD[] = "PrakivaSetup";
        constexpr uint16_t HTTP_PORT = 8080, DISCOVERY_PORT = 4210;
        constexpr char DISCOVERY_REQUEST[] = "PRAKIVA_DISCOVER_V1";
        constexpr uint8_t BOOT_CONNECT_ATTEMPTS = 5;
        constexpr uint32_t CONNECT_TIMEOUT_MS = 5000;
        constexpr uint32_t RETRY_INTERVAL_MS = 10000;
        constexpr uint32_t MODE_SWITCH_DELAY_MS = 1800;

        const IPAddress AP_IP(192, 168, 10, 1), AP_GATEWAY(192, 168, 10, 1), AP_SUBNET(255, 255, 255, 0);
        WebServer server(HTTP_PORT);
        void timedSend(WebServer &http,int code,const char *contentType,const String &body) {
            ScopedNetworkTiming timing(NetworkPhase::ResponseSend);
            http.send(code,contentType,body);
        }

        // Bound incoming JSON while it is streamed. Do not let WebServer allocate
        // an arbitrary Content-Length before the endpoint can reject it.
        class IncomingEndpointHandler final:public RequestHandler {
            String body;
            bool rawBody=false;
            bool admitted=false;
            int rejected=0;
            uint32_t retry=0;
            void reject(WebServer &http,int code,const char *reason) {
                rejected=code;
                if(code==429)http.sendHeader("Retry-After",String((retry+999)/1000));
                JsonDocument error{psramJsonAllocator()};error["error"]=reason;
                String json;serializeJson(error,json);http.setContentLength(json.length());timedSend(http,code,"application/json",json);
            }
        public:
            bool canHandle(WebServer &http,HTTPMethod,const String &uri)override {
                if(resourceManager.incomingDeclaration(uri.c_str()).isNull())return false;
                identifyHttpHandler(HttpHandlerKind::IncomingEndpoint);
                body="";rawBody=false;admitted=false;rejected=0;retry=0;
                http.client().setTimeout(200);
                const int code=recoveryActive()?503:resourceManager.admitIncoming(uri.c_str(),retry);
                if(code){reject(http,code,code==423?"DEBUG_ACTIVE":code==429?"FLOOD_CONTROL":code==410?"ENDPOINT_RETIRED":"ENDPOINT_UNAVAILABLE");http.client().setTimeout(1);http.client().stop();}
                else admitted=true;
                return true;
            }
            bool canRaw(WebServer &http,const String &)override {
                http.client().setTimeout(200);return true;
            }
            bool canUpload(WebServer &,const String &)override{return true;}
            void upload(WebServer &http,const String &,HTTPUpload &)override {
                if(!rejected)reject(http,415,"JSON_REQUIRED");
                http.client().setTimeout(1);http.client().stop();
            }
            void raw(WebServer &http,const String &uri,HTTPRaw &chunk)override {
                if(chunk.status==RAW_START) {
                    rawBody=true;body="";
                    JsonObjectConst declaration=resourceManager.incomingDeclaration(uri.c_str());
                    if(!rejected&&!endpointSecretMatches(declaration["secret_key"]|"",http.header("X-Endpoint-Key").c_str()))reject(http,401,"UNAUTHENTICATED");
                    if(!rejected&&(http.method()!=HTTP_POST||String(declaration["protocol"]|"")!="http-post"))reject(http,405,"METHOD_NOT_ALLOWED");
                    String contentType=http.header("Content-Type");contentType.toLowerCase();
                    if(!rejected&&!contentType.startsWith("application/json"))reject(http,415,"JSON_REQUIRED");
                    if(!rejected&&(http.clientContentLength()<0||http.clientContentLength()>int(ENDPOINT_BODY_LIMIT)))reject(http,413,"PAYLOAD_TOO_LARGE");
                    if(!rejected&&!http.header("Transfer-Encoding").isEmpty())reject(http,411,"CONTENT_LENGTH_REQUIRED");
                    if(rejected){http.client().setTimeout(1);http.client().stop();}
                } else if(chunk.status==RAW_WRITE&&!rejected) {
                    if(body.length()+chunk.currentSize>ENDPOINT_BODY_LIMIT||!body.concat(reinterpret_cast<const char *>(chunk.buf),chunk.currentSize)) {reject(http,413,"PAYLOAD_TOO_LARGE");http.client().setTimeout(1);http.client().stop();}
                } else if(chunk.status==RAW_ABORTED)body="";
            }
            bool handle(WebServer &http,HTTPMethod method,const String &uri)override {
                ScopedHttpHandlerTiming timing(HttpHandlerKind::IncomingEndpoint);
                if(rejected)return true;
                JsonObjectConst declaration=resourceManager.incomingDeclaration(uri.c_str());
                const char *protocol=method==HTTP_POST?"http-post":method==HTTP_GET?"http-get":"unsupported";
                if(method==HTTP_GET) {
                    JsonDocument query{psramJsonAllocator()};query.to<JsonObject>();
                    if(http.args()>16){reject(http,400,"TOO_MANY_ARGUMENTS");return true;}
                    for(int i=0;i<http.args();++i) {
                        String name=http.argName(i),value=http.arg(i);
                        if(value.length()>128||!query[name].isUnbound()){reject(http,400,"INVALID_ARGUMENTS");return true;}
                        if(String(declaration["returns"][name]|"")=="string")query[name]=value;
                        else {JsonDocument scalar{psramJsonAllocator()};if(deserializeJson(scalar,value)){reject(http,400,"INVALID_ARGUMENTS");return true;}query[name].set(scalar.as<JsonVariantConst>());}
                    }
                    body="";serializeJson(query,body);
                } else if(method==HTTP_POST&&!rawBody) {reject(http,415,"JSON_REQUIRED");return true;}
                if(body.isEmpty())body="{}";
                JsonDocument response{psramJsonAllocator()};
                const int code=resourceManager.receive(uri.c_str(),protocol,http.header("X-Endpoint-Key").c_str(),body,response,retry,admitted);
                if(code==429)http.sendHeader("Retry-After",String((retry+999)/1000));
                String json;serializeJson(response,json);timedSend(http,code,"application/json",json);body="";return true;
            }
        };

        WiFiUDP discoveryUdp;
        bool wifiApiReady = false, apActive = false, pendingSwitch = false, configuredSta = false;
        String savedType = "AP", savedSsid = FACTORY_SSID, savedPassword = FACTORY_PASSWORD;
        String pendingType, pendingSsid, pendingPassword;
        uint32_t pendingAt = 0, nextRetryAt = 0;
        String statusText = "starting";

        void setStatus(const String &value)
        {
            if (statusText != value)
            {
                statusText = value;
                if (value == "connected")
                    setIndicatorState(IndicatorState::Operational);
                else if (value == "connecting" || value == "switching_network")
                    setIndicatorState(IndicatorState::WifiConnecting);
                else if (value == "reconnecting")
                    setIndicatorState(IndicatorState::WifiReconnecting);
                else if (value == "recovery_ap")
                    setIndicatorState(IndicatorState::RecoveryAccessPoint);
                else if (value == "configuration_error")
                    setIndicatorFault(IndicatorFault::WifiServiceInitialization);
            }
        }

        void loadConfig()
        {
            Preferences p;
            if (!p.begin(WIFI_NS, true))
                return;
            String t = p.getString(TYPE_KEY, "AP"), s = p.getString(SSID_KEY, FACTORY_SSID), pw = p.getString(PASS_KEY, FACTORY_PASSWORD);
            p.end();
            if ((t == "AP" || t == "STA") && !s.isEmpty())
            {
                savedType = t;
                savedSsid = s;
                savedPassword = pw;
            }
        }
        bool persistConfig(const String &t, const String &s, const String &pw)
        {
            Preferences p;
            if (!p.begin(WIFI_NS, false))
                return false;

            p.putString(TYPE_KEY, t);
            p.putString(SSID_KEY, s);
            p.putString(PASS_KEY, pw);

            const bool ok =
                p.getString(TYPE_KEY, "") == t &&
                p.getString(SSID_KEY, "") == s &&
                p.getString(PASS_KEY, "") == pw;

            p.end();
            return ok;
        }

        void startAp(const String &ssid, const String &password)
        {
            WiFi.disconnect(false, false);
            WiFi.mode(WIFI_AP);
            WiFi.softAPConfig(AP_IP, AP_GATEWAY, AP_SUBNET);
            if (!WiFi.softAP(ssid.c_str(), password.c_str(), 1, false, 4))
            {
                setStatus("configuration_error");
                PRAKIVA_LOGE("WIFI", "AP start failed");
                return;
            }
            apActive = true;
            configuredSta = false;
            setStatus("recovery_ap");
            PRAKIVA_LOGI("WIFI", "AP started: %s at %s", ssid.c_str(), WiFi.softAPIP().toString().c_str());
        }
        bool trySta(const String &ssid, const String &password, uint32_t timeout)
        {
            WiFi.begin(ssid.c_str(), password.c_str());
            uint32_t start = millis();
            while (WiFi.status() != WL_CONNECTED && millis() - start < timeout)
            {
                delay(100);
            }
            return WiFi.status() == WL_CONNECTED;
        }
        void handleHealth()
        {
            ScopedHttpHandlerTiming timing(HttpHandlerKind::Health);
            String body = "{\"status\":\"ok\",\"wifi_status\":\"" + statusText + "\"}";
            timedSend(server,200, "application/json", body);
        }
        void handleProtocol()
        {
            ScopedHttpHandlerTiming timing(HttpHandlerKind::Protocol);
            recordApiOperation(nullptr);
            if (!server.hasArg("plain"))
            {
                timedSend(server,400, "application/json", "{\"status\":\"error\",\"error\":{\"code\":\"MISSING_BODY\",\"message\":\"A JSON request body is required.\"}}");
                return;
            }

            String requestBody = server.arg("plain");

            const bool largeRequest = requestBody.length() >= 8192;
            if (largeRequest) prakiva::logApplyMemory("HTTP body received");
            String response;
            {ScopedNetworkTiming apiTiming(NetworkPhase::ApiProcessing);response=handleProtocolRequest(requestBody);}
            requestBody = String();
            if (largeRequest) prakiva::logApplyMemory("protocol returned");
            timedSend(server,200, "application/json", response);
            if (largeRequest) prakiva::logApplyMemory("HTTP response sent");
        }
        // Bounded multipart chunks; commit only after the complete HTTP request.
        // Flash-write staging stays internal, but occupies RAM only during an upload.
        uint8_t *otaBuffer = nullptr;
        bool otaNoMemory = false;
        void releaseOtaBuffer() { heap_caps_free(otaBuffer); otaBuffer = nullptr; }
        size_t otaLength = 0;
        bool otaComplete = false, otaAccept = false;
        void receiveOtaChunk() {
            HTTPUpload &upload = server.upload();
            if (upload.status == UPLOAD_FILE_START) {
                releaseOtaBuffer(); otaNoMemory = false;
                otaLength = 0; otaComplete = false;
                otaAccept = upload.name == "chunk" && isOwnerSessionValid(server.header("X-Session-Token"));
                if (otaAccept) {
                    otaBuffer = static_cast<uint8_t *>(heap_caps_malloc(OTA_CHUNK_MAX, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
                    otaNoMemory = !otaBuffer; otaAccept = !otaNoMemory;
                }
            } else if (upload.status == UPLOAD_FILE_WRITE) {
                if (!otaAccept || upload.currentSize > OTA_CHUNK_MAX-otaLength) { otaAccept=false; return; }
                memcpy(otaBuffer+otaLength, upload.buf, upload.currentSize); otaLength += upload.currentSize;
            } else if (upload.status == UPLOAD_FILE_END) {
                otaComplete = otaAccept && otaLength == upload.totalSize;
            } else if (upload.status == UPLOAD_FILE_ABORTED) {
                otaComplete = otaAccept = false; otaLength=0;
                releaseOtaBuffer();
            }
        }
        void handleOtaChunk() {
            ScopedHttpHandlerTiming timing(HttpHandlerKind::OtaUpload);
            const String token = server.header("X-Session-Token");
            const String offsetText = server.header("X-OTA-Offset");
            bool valid = offsetText.length() > 0 && offsetText.length() <= 7;
            for (size_t i=0;i<offsetText.length();++i) if (offsetText[i]<'0' || offsetText[i]>'9') valid=false;
            const char *error = !isOwnerSessionValid(token) ? "UNAUTHENTICATED" :
                (otaNoMemory ? "OTA_NO_MEMORY" : !otaComplete || !valid ? "OTA_INVALID_CHUNK" : writeOtaChunk(token, offsetText.toInt(), otaBuffer, otaLength));
            releaseOtaBuffer(); otaNoMemory = false;
            otaComplete = otaAccept = false; otaLength=0;
            JsonDocument response{psramJsonAllocator()};
            response["status"] = error ? "error" : "ok";
            if (error) response["error"]["code"] = error;
            else appendOtaStatus(response["data"].to<JsonObject>());
            String body; serializeJson(response,body);
            timedSend(server,error ? 400 : 200,"application/json",body);
        }
        void handleDiscovery()
        {
            int packetSize = discoveryUdp.parsePacket();
            if (packetSize <= 0)
                return;
            constexpr size_t N = 64;
            if (packetSize >= N)
            {
                while (discoveryUdp.available())
                    discoveryUdp.read();
                return;
            }
            char packet[N];
            int n = discoveryUdp.read(packet, packetSize);
            if (n <= 0)
                return;
            packet[n] = '\0';
            if (strcmp(packet, DISCOVERY_REQUEST) != 0)
                return;
            String response = "{\"type\":\"prakiva_discovery_response\",\"protocol_version\":\"0.1\",\"device_id\":\"" + String(getDeviceId()) + "\",\"http_port\":" + String(HTTP_PORT) + ",\"wifi_status\":\"" + statusText + "\"}";
            discoveryUdp.beginPacket(discoveryUdp.remoteIP(), discoveryUdp.remotePort());
            discoveryUdp.write((const uint8_t *)response.c_str(), response.length());
            discoveryUdp.endPacket();
        }
        void performPendingSwitch()
        {
            if (!pendingSwitch || (uint32_t)(millis() - pendingAt) < MODE_SWITCH_DELAY_MS)
                return;
            pendingSwitch = false;
            if (pendingType == "AP")
            {
                savedType = pendingType;
                savedSsid = pendingSsid;
                savedPassword = pendingPassword;
                startAp(savedSsid, savedPassword);
                return;
            }
            WiFi.softAPdisconnect(true);
            WiFi.mode(WIFI_STA);
            WiFi.begin(savedSsid.c_str(), savedPassword.c_str());
            apActive = false;
            configuredSta = true;
            setStatus("connecting");
            nextRetryAt = millis() + RETRY_INTERVAL_MS;
            PRAKIVA_LOGI("WIFI", "Switching to station mode");
        }
    } // namespace

    bool beginWifiApi()
    {
        if (wifiApiReady)
            return true;
        setIndicatorState(IndicatorState::WifiConnecting);
        loadConfig();
        if (savedType == "STA")
        {
            WiFi.mode(WIFI_STA);
            setStatus("connecting");
            bool connected = false;
            for (uint8_t i = 0; i < BOOT_CONNECT_ATTEMPTS && !connected; i++)
            {
                connected = trySta(savedSsid, savedPassword, CONNECT_TIMEOUT_MS);
            }
            if (connected)
            {
                configuredSta = true;
                setStatus("connected");
                PRAKIVA_LOGI("WIFI", "Connected, IP: %s", WiFi.localIP().toString().c_str());
            }
            else
            {
                PRAKIVA_LOGW("WIFI", "Boot attempts exhausted; starting factory recovery AP");
                startAp(FACTORY_SSID, FACTORY_PASSWORD);
            }
        }
        else
            startAp(savedSsid, savedPassword);
        server.on("/health", HTTP_GET, handleHealth);
        server.on("/api/v1", HTTP_POST, handleProtocol);
        server.onNotFound([](){ScopedHttpHandlerTiming timing(HttpHandlerKind::NotFound);timedSend(server,404,"application/json","{\"error\":\"NOT_FOUND\"}");});
        const char *otaHeaders[] = {"X-Session-Token", "X-OTA-Offset", "X-Endpoint-Key", "Content-Type", "Transfer-Encoding"};
        server.collectHeaders(otaHeaders, 5);
        server.on("/api/v1/ota/upload", HTTP_POST, handleOtaChunk, receiveOtaChunk);
        server.addHandler(new IncomingEndpointHandler());
        server.begin();
        if (!discoveryUdp.begin(DISCOVERY_PORT))
        {
            PRAKIVA_LOGE("DISCOVERY", "UDP begin failed");
            setIndicatorFault(IndicatorFault::DiscoveryInitialization);
            return false;
        }
        wifiApiReady = true;
        return true;
    }
    void handleWifiApi()
    {
        if (!wifiApiReady)
            return;
        const uint64_t maintenanceStart=esp_timer_get_time();
        updateOwnerAuthentication();
        performPendingSwitch();
        if (configuredSta && !pendingSwitch)
        {
            if (WiFi.status() == WL_CONNECTED)
            {
                setStatus("connected");
            }
            else
            {
                setStatus("reconnecting");
                if ((int32_t)(millis() - nextRetryAt) >= 0)
                {
                    WiFi.reconnect();
                    nextRetryAt = millis() + RETRY_INTERVAL_MS;
                }
            }
        }
        pollOta();
        otaComplete = otaAccept = false; otaLength=0;
        recordNetworkPhase(NetworkPhase::Maintenance,esp_timer_get_time()-maintenanceStart);
        beginHttpTiming();
        server.handleClient();
        endHttpTiming();
        ScopedNetworkTiming discoveryTiming(NetworkPhase::Discovery);
        handleDiscovery();
    }
    const char *wifiModeName() { return savedType.c_str(); }
    String wifiStatusName() { return statusText; }
    bool configureWifi(const String &type, const String &ssid, const String &password, String &errorCode, String &errorMessage)
    {
        if (type != "AP" && type != "STA")
        {
            errorCode = "INVALID_WIFI_TYPE";
            errorMessage = "wifi_type must be AP or STA.";
            return false;
        }
        if (ssid.isEmpty() || ssid.length() > 32)
        {
            errorCode = "INVALID_SSID";
            errorMessage = "SSID must contain 1 to 32 characters.";
            return false;
        }
        if (password.length() > 63 || (type == "AP" && password.length() > 0 && password.length() < 8))
        {
            errorCode = "INVALID_PASSWORD";
            errorMessage = "Password must be empty or at least 8 characters for AP mode, and no more than 63 characters.";
            return false;
        }
        if (type == "AP")
        {
            if (!persistConfig("AP", ssid, password))
            {
                errorCode = "STORAGE_FAILURE";
                errorMessage = "Wi-Fi settings could not be saved.";
                return false;
            }
            pendingType = "AP";
            pendingSsid = ssid;
            pendingPassword = password;
            pendingSwitch = true;
            pendingAt = millis();
            setStatus("switching_network");
            errorCode = "";
            errorMessage = "";
            return true;
        }
        // Disconnect any existing station first so WL_CONNECTED cannot accidentally
        // make the proposed credentials appear successful.
        WiFi.disconnect(false, false);
        WiFi.mode(WIFI_AP_STA);
        delay(100);
        WiFi.begin(ssid.c_str(), password.c_str());
        const uint32_t started = millis();
        while (WiFi.status() != WL_CONNECTED && millis() - started < 20000)
        {
            delay(100);
        }
        if (WiFi.status() != WL_CONNECTED)
        {
            PRAKIVA_LOGE("WIFI", "Candidate network failed: %s", ssid.c_str());
            // Do not persist the failed candidate. Restore a known way to reach the device.
            startAp(FACTORY_SSID, FACTORY_PASSWORD);
            errorCode = "WIFI_CONNECTION_FAILED";
            errorMessage = "Could not connect to that network. Credentials were not saved; connect to the Prakiva recovery WiFi and try again.";
            return false;
        }
        if (!persistConfig("STA", ssid, password))
        {
            PRAKIVA_LOGE("WIFI", "Connected to candidate, but persistence verification failed");
            startAp(FACTORY_SSID, FACTORY_PASSWORD);
            errorCode = "STORAGE_FAILURE";
            errorMessage = "Wi-Fi connection succeeded, but settings could not be verified in storage. Factory recovery WiFi has been started.";
            return false;
        }
        savedType = "STA";
        savedSsid = ssid;
        savedPassword = password;
        pendingType = "STA";
        pendingSsid = ssid;
        pendingPassword = password;
        pendingSwitch = true;
        pendingAt = millis();
        setStatus("switching_network");
        errorCode = "";
        errorMessage = "";
        return true;
    }
    void resetWifiToFactory()
    {
        if (persistConfig("AP", FACTORY_SSID, FACTORY_PASSWORD))
        {
            savedType = "AP";
            savedSsid = FACTORY_SSID;
            savedPassword = FACTORY_PASSWORD;
            pendingType = "AP";
            pendingSsid = savedSsid;
            pendingPassword = savedPassword;
            pendingSwitch = true;
            pendingAt = millis();
            setStatus("switching_network");
        }
    }
} // namespace prakiva
