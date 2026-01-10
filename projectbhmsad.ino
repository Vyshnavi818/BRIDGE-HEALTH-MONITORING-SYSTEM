#include <Wire.h>
#include <HX711.h>
#include <MPU6050.h>
#include <WiFi.h>
#include <WebServer.h>
#include <HTTPClient.h>

// -------------------- WIFI --------------------
const char* ssid = "meghana";
const char* password = "123456789";
//-------password must contain only numbers-----

// -------------------- TELEGRAM --------------------
String botToken = "8424279749:AAGLWc3x94f9ED6SZYNvJ8M6lXhzRLXj97k";
String chatId   = "7562426510"; // replace with your actual chat ID

// ---------- SENSOR PINS ----------
#define LOADCELL_DOUT_PIN 4
#define LOADCELL_SCK_PIN  5

#define LED_GREEN 14
#define LED_RED   27
#define BUZZER    23
#define SDA       21
#define SCL       22

// ---------- LIMITS ----------
float CALIBRATION_FACTOR = 6500.0; // you need to calibrate this for your load cell
const float OVERLOAD_KG  = 0.5;  // set realistic overload based on load cell
const float MIN_WEIGHT_KG = 0.05;  // noise threshold
const float TILT_LIMIT_DEG = 10.0;

// ---------- SENSOR OBJECTS ----------
HX711 scale;
MPU6050 mpu;
WebServer server(80);

// ---------- SENSOR DATA ----------
float weight = 0.0;
float tilt   = 0.0;

// ---------- ALERT FLAG ----------
bool alertSent = false;

// ---------- SAFE / ALERT STATES ----------
void safeState() {
  digitalWrite(LED_GREEN, HIGH);
  digitalWrite(LED_RED, LOW);
  noTone(BUZZER);
}

void alertState() {
  digitalWrite(LED_GREEN, LOW);
  digitalWrite(LED_RED, HIGH);
  tone(BUZZER, 1000);
}

// ---------- TILT FUNCTION ----------
float getTiltDeg() {
  int16_t ax, ay, az;
  mpu.getAcceleration(&ax, &ay, &az);
  float t = atan2((float)ay, (float)abs(az)) * 180.0 / PI;
  return abs(t);
}

// ---------- TELEGRAM FUNCTION ----------
void sendTelegram(String message) {
  if (WiFi.status() == WL_CONNECTED) {
    HTTPClient http;
    String url = "https://api.telegram.org/bot" + botToken +
                 "/sendMessage?chat_id=" + chatId +
                 "&text=" + message;
    http.begin(url);
    int httpCode = http.GET();
    if (httpCode > 0) Serial.println("Telegram sent: " + message);
    else Serial.println("Telegram failed");
    http.end();
  } else {
    Serial.println("WiFi disconnected, cannot send Telegram");
  }
}

// ---------- WEB PAGE ----------
void handleRoot() {
  String html = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
<title>BHMS Dashboard</title>
<style>
body { font-family: Arial; background:#0f172a; color:white; text-align:center; }
.card { background:#111827; padding:20px; margin:20px auto; width:300px; border-radius:10px; }
.value { font-size:32px; color:#38bdf8; }
</style>
</head>

<body>
<h2>Bridge Health Monitoring System</h2>

<div class="card">
<h3>Weight</h3>
<div class="value" id="weight">0 kg</div>
</div>

<div class="card">
<h3>Tilt</h3>
<div class="value" id="tilt">0 deg</div>
</div>

<script>
setInterval(function(){
  fetch("/data")
  .then(res => res.json())
  .then(d => {
    document.getElementById("weight").innerHTML = d.weight + " kg";
    document.getElementById("tilt").innerHTML = d.tilt + " deg";
  });
}, 1000);
</script>

</body>
</html>
)rawliteral";

  server.send(200, "text/html", html);
}

// ---------- JSON DATA ----------
void handleData() {
  String json = "{";
  json += "\"weight\":" + String(weight,2) + ",";
  json += "\"tilt\":" + String(tilt,1);
  json += "}";
  server.send(200, "application/json", json);
}

// ---------- SETUP ----------
void setup() {
  Serial.begin(115200);

  pinMode(LED_GREEN, OUTPUT);
  pinMode(LED_RED, OUTPUT);
  pinMode(BUZZER, OUTPUT);

  scale.begin(LOADCELL_DOUT_PIN, LOADCELL_SCK_PIN);
  scale.set_scale(CALIBRATION_FACTOR);
  scale.tare();

  Wire.begin(SDA, SCL);
  mpu.initialize();

  WiFi.begin(ssid, password);
  Serial.print("Connecting to WiFi");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println();
  Serial.print("IP Address: ");
  Serial.println(WiFi.localIP());

  server.on("/", handleRoot);
  server.on("/data", handleData);
  server.begin();

  sendTelegram("✅ Bridge Health Monitoring System Started");
}

// ---------- LOOP ----------
void loop() {
  server.handleClient();

  if (scale.is_ready()) {
    float rawWeight = scale.get_units(10); // get average of 10 readings

    // ---- NOISE FILTER ----
    weight = (abs(rawWeight) < MIN_WEIGHT_KG) ? 0.0 : rawWeight;
    tilt = getTiltDeg();

    Serial.print("Weight: ");
    Serial.print(weight, 2);
    Serial.print(" kg | Tilt: ");
    Serial.print(tilt, 1);
    Serial.println(" deg");

    // ---------- SAFE / ALERT ----------
    if (weight > OVERLOAD_KG || tilt > TILT_LIMIT_DEG) {
      alertState();

      if (!alertSent) {
        String alertMsg = "🚨 BRIDGE ALERT 🚨\n";
        alertMsg += "Unsafe Condition!\n";
        alertMsg += "Weight: " + String(weight,2) + " kg\n";
        alertMsg += "Tilt: " + String(tilt,1) + " deg";
        sendTelegram(alertMsg);
        alertSent = true; // send only once
      }
    } else {
      safeState();
      alertSent = false; // reset when back to safe
    }
  }

  delay(300);

}
