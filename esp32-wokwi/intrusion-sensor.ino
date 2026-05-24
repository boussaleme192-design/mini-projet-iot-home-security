/*
 * Mini Projet 4 - Intrusion Sensor
 *
 * Reads a PIR motion detector on an ESP32 and sends a JSON alert
 * to the Flask central server over HTTPS, authenticated with an API key.
 *
 * Pinout (matches diagram.json on Wokwi):
 *   - PIR data ........... GPIO 13
 *   - Red LED  ........... GPIO 2  (active intrusion indicator)
 *   - Buzzer  ............ GPIO 4  (audible alarm, brief beep)
 *
 * Before running:
 *   - Set WIFI_SSID / WIFI_PASSWORD to your AP credentials.
 *     (On Wokwi simulator the open SSID "Wokwi-GUEST" works out of the box.)
 *   - Set SERVER_HOST to the public URL of your Flask server.
 *     For local development with Wokwi, expose your server with ngrok / cloudflared
 *     and paste the https URL here.
 *   - Set API_KEY to the same value as the API_KEY env var of the server.
 */

#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>

// ----------- USER CONFIG ------------------------------------------------------

static const char* WIFI_SSID     = "Wokwi-GUEST";
static const char* WIFI_PASSWORD = "";  // open on Wokwi

// Replace with your Flask server URL (https://<host-or-ngrok>:<port>/api/alert)
static const char* SERVER_URL = "https://your-ngrok-id.ngrok-free.app/api/alert";

// Must match API_KEY in the server's .env
static const char* API_KEY = "esp32-shared-key-change-me-now";

// Sensor identity (must be unique per ESP)
static const char* SENSOR_NAME     = "ESP1";
static const char* SENSOR_LOCATION = "Salon - rez-de-chaussee";

// ----------- HARDWARE PINS ----------------------------------------------------

static const int PIN_PIR    = 13;
static const int PIN_LED    = 2;
static const int PIN_BUZZER = 4;

// ----------- BEHAVIOR ---------------------------------------------------------

static const unsigned long DEBOUNCE_MS    = 5000;   // ignore re-triggers within 5 s
static const unsigned long BEEP_MS        = 800;
static const unsigned long LED_ON_MS      = 4000;
static const unsigned long WIFI_TIMEOUT_MS = 20000;

unsigned long lastTriggerMs = 0;
unsigned long ledOffAt      = 0;
unsigned long buzzerOffAt   = 0;

void setLed(bool on) {
    digitalWrite(PIN_LED, on ? HIGH : LOW);
}

void setBuzzer(bool on) {
    digitalWrite(PIN_BUZZER, on ? HIGH : LOW);
}

bool connectWifi() {
    Serial.printf("[wifi] Connecting to '%s' ...\n", WIFI_SSID);
    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    unsigned long start = millis();
    while (WiFi.status() != WL_CONNECTED) {
        delay(250);
        Serial.print('.');
        if (millis() - start > WIFI_TIMEOUT_MS) {
            Serial.println("\n[wifi] Connection failed (timeout).");
            return false;
        }
    }
    Serial.printf("\n[wifi] Connected. IP=%s RSSI=%d\n",
                  WiFi.localIP().toString().c_str(), WiFi.RSSI());
    return true;
}

bool sendAlert(int rawValue) {
    if (WiFi.status() != WL_CONNECTED && !connectWifi()) return false;

    WiFiClientSecure client;
    // Self-signed certificate from generate_cert.py - skip validation for the demo.
    // For production, embed the server CA via client.setCACert(rootCA) instead.
    client.setInsecure();

    HTTPClient https;
    if (!https.begin(client, SERVER_URL)) {
        Serial.println("[http] begin() failed");
        return false;
    }

    https.addHeader("Content-Type", "application/json");
    https.addHeader("X-API-Key", API_KEY);
    https.setTimeout(8000);

    StaticJsonDocument<256> doc;
    doc["sensor"]   = SENSOR_NAME;
    doc["location"] = SENSOR_LOCATION;
    doc["event"]    = "motion";
    doc["severity"] = "high";
    doc["value"]    = rawValue;
    doc["uptime_s"] = (unsigned long)(millis() / 1000UL);

    String body;
    serializeJson(doc, body);
    Serial.printf("[http] POST %s\n      payload=%s\n", SERVER_URL, body.c_str());

    int status = https.POST(body);
    String response = https.getString();
    https.end();

    Serial.printf("[http] status=%d response=%s\n", status, response.c_str());
    return status >= 200 && status < 300;
}

void handleMotion(int rawValue) {
    unsigned long now = millis();
    if (now - lastTriggerMs < DEBOUNCE_MS) return;  // debounce
    lastTriggerMs = now;

    Serial.println("[event] Motion detected!");
    setLed(true);
    setBuzzer(true);
    ledOffAt    = now + LED_ON_MS;
    buzzerOffAt = now + BEEP_MS;

    bool ok = sendAlert(rawValue);
    if (!ok) Serial.println("[event] Alert NOT delivered to server.");
}

void setup() {
    Serial.begin(115200);
    delay(200);

    pinMode(PIN_PIR, INPUT);
    pinMode(PIN_LED, OUTPUT);
    pinMode(PIN_BUZZER, OUTPUT);
    setLed(false);
    setBuzzer(false);

    Serial.println("\n=== Mini Projet 4 - Intrusion Sensor ===");
    Serial.printf("Sensor: %s @ %s\n", SENSOR_NAME, SENSOR_LOCATION);

    connectWifi();
}

void loop() {
    int v = digitalRead(PIN_PIR);
    if (v == HIGH) handleMotion(v);

    unsigned long now = millis();
    if (ledOffAt    && now >= ledOffAt)    { setLed(false);    ledOffAt    = 0; }
    if (buzzerOffAt && now >= buzzerOffAt) { setBuzzer(false); buzzerOffAt = 0; }

    delay(50);
}
