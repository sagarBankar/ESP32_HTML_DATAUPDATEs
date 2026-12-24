
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <Wire.h>
#include <Adafruit_ADS1X15.h>
#include <time.h>

// ================= WIFI =================
const char* ssid     = "YOUR_WIFI_SSID";
const char* password = "YOUR_WIFI_PASSWORD";


int highmastervalue = 0;  // 4 bytes
int lowmastervalue  = 0;  // 4 bytes

// ================= SERVER =================
WebServer server(80);
Adafruit_ADS1115 ads;

// ================= PRESSURE =================
float minPressure = 199633;
float maxPressure = 200343;

float adcMin = 0.0;
float adcMax = 25000.0;

float final_reading_in_micron = 0.0;
#define FILTER_SIZE 10

float pressureBuffer[FILTER_SIZE] = {};
int pressureIndex = 0;
int pressureSamples = 0;
byte selectedprogram_from_mem = 0;
bool programSelected = false;


float convertADC(long adc)
{
 const float x1 = 9855.0f;
 const float x2 = 14801.0f;
  return highmastervalue +
  (adc - x1) * (lowmastervalue - highmastervalue) / (x2 - x1);
}




// ================= INTERPOLATION =================
float interpolatePressure(float adcValue)
{
  if (adcMax == adcMin)
    return 0;

  float pressure =
      minPressure +
      ((adcValue - adcMin) * (maxPressure - minPressure)) /
      (adcMax - adcMin);

  return pressure;
}

// ================= SENSOR UPDATE =================
void updateSensor()
{
   long sum = 0;
    for (int i = 0; i < 20; i++)
       {
        sum += ads.readADC_SingleEnded(0);
        delay(2);
        }

        long adcCount = sum / 20;
         pressureBuffer[pressureIndex] = convertADC(adcCount);
        pressureIndex = (pressureIndex + 1) % FILTER_SIZE;

        if (pressureSamples < FILTER_SIZE)
        {
            pressureSamples++;
        }

        float filteredPressure = 0;
            for (int i = 0; i < pressureSamples; i++) {
                filteredPressure += pressureBuffer[i];
                }
        filteredPressure /= pressureSamples;
        final_reading_in_micron = filteredPressure;
}

// ================= PRESSURE ENDPOINT =================
void handlePressure()
{
  server.send(200, "text/plain",
              String(final_reading_in_micron, 2));
}

// ================= SET LIMITS ENDPOINT =================
void handleSetLimits()
{
  if (!server.hasArg("min") || !server.hasArg("max"))
  {
    server.send(400, "text/plain", "Missing Min or Max");
    return;
  }

  float newMin = server.arg("min").toFloat();
  float newMax = server.arg("max").toFloat();

  if (newMin >= newMax)
  {
    server.send(400, "text/plain", "Invalid pressure range");
    return;
  }

highmastervalue = newMax;
lowmastervalue = newMin;
  minPressure = newMin;
  maxPressure = newMax;

  server.send(200, "text/plain", "Pressure limits updated");

  Serial.println("Pressure calibration updated");
  Serial.print("Min Pressure: ");
  Serial.println(minPressure);
  Serial.print("Max Pressure: ");
  Serial.println(maxPressure);
}

// ================= TIME =================
void handleTime()
{
  struct tm timeinfo;

  if (!getLocalTime(&timeinfo))
  {
    server.send(200, "text/plain", "--:--:--");
    return;
  }

  char buffer[20];
  strftime(buffer, sizeof(buffer), "%H:%M:%S", &timeinfo);

  server.send(200, "text/plain", buffer);
}

// ================= DATE =================
void handleDate()
{
  struct tm timeinfo;

  if (!getLocalTime(&timeinfo))
  {
    server.send(200, "text/plain", "--/--/----");
    return;
  }

  char buffer[20];
  strftime(buffer, sizeof(buffer), "%d-%m-%Y", &timeinfo);

  server.send(200, "text/plain", buffer);
}

// ================= WEB PAGE =================
void handleRoot()
{
  String page = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1">

<title>ESP32 Pressure Monitor</title>

<style>
body {
  background:#101827;
  color:white;
  font-family:Arial;
  text-align:center;
  margin:0;
  padding:20px;
}

.card {
  background:#1c293b;
  padding:20px;
  margin:15px auto;
  max-width:450px;
  border-radius:15px;
}

.pressure {
  font-size:48px;
  font-weight:bold;
  color:#28d99a;
}

.status {
  font-size:22px;
  font-weight:bold;
  color:#28d99a;
}

input {
  width:90%;
  padding:12px;
  margin:8px;
  border-radius:8px;
  border:none;
  font-size:18px;
}

button {
  padding:12px 20px;
  margin:8px;
  border-radius:8px;
  border:none;
  background:#168cff;
  color:white;
  font-size:16px;
  cursor:pointer;
}
</style>
</head>

<body>

<h2>ESP32 Pressure Monitor</h2>

<div class="card">
  <div>Live Pressure</div>
  <div id="pressValue" class="pressure">0.00</div>
  <div>Micron</div>
  <div id="status" class="status">WAITING</div>
  <div id="date"></div>
  <div id="time"></div>
</div>

<div class="card">
  <h3>Pressure Calibration</h3>

  <label>Enter Low Master Value (Micron)</label>
  <input type="number" id="minPressure" value="100">

  <label>Enter High Master Value(Micron)</label>
  <input type="number" id="maxPressure" value="500">

  <button onclick="saveLimits()">SAVE </button>
</div>

<div class="card">
  <h3>Pressure Data Logger</h3>
  <button onclick="downloadCSV()">Download CSV</button>
  <button onclick="clearLog()">Clear Log</button>
  <div id="logCount">0 Records</div>
</div>

<script>
let MIN_LIMIT = 199633;
let MAX_LIMIT = 200343;

let pressureLog = [];

function loadLimits()
{
  let minSaved = localStorage.getItem("minPressure");
  let maxSaved = localStorage.getItem("maxPressure");

  if(minSaved !== null)
    MIN_LIMIT = Number(minSaved);

  if(maxSaved !== null)
    MAX_LIMIT = Number(maxSaved);

  document.getElementById("minPressure").value = MIN_LIMIT;
  document.getElementById("maxPressure").value = MAX_LIMIT;
}

async function saveLimits()
{
  let min = Number(document.getElementById("minPressure").value);
  let max = Number(document.getElementById("maxPressure").value);

  if(min >= max)
  {
    alert("Maximum must be greater than minimum");
    return;
  }

  try
  {
    let response = await fetch(
      `/setLimits?min=${encodeURIComponent(min)}&max=${encodeURIComponent(max)}`
    );

    if(!response.ok)
    {
      alert("ESP32 rejected the values");
      return;
    }

    MIN_LIMIT = min;
    MAX_LIMIT = max;

    localStorage.setItem("minPressure", min);
    localStorage.setItem("maxPressure", max);

    alert("Limits updated in ESP32");
  }
  catch(error)
  {
    alert("ESP32 communication failed");
  }
}

async function update()
{
  try
  {
    let response = await fetch("/press");
    let value = Number(await response.text());

    let color = "#28d99a";
    let status = "NORMAL";

    if(value < MIN_LIMIT)
    {
      color = "#ff5364";
      status = "LOW PRESSURE";
    }
    else if(value > MAX_LIMIT)
    {
      color = "#ff5364";
      status = "HIGH PRESSURE";
    }

    document.getElementById("pressValue").textContent =
      value.toFixed(2);

    document.getElementById("pressValue").style.color = color;
    document.getElementById("status").style.color = color;
    document.getElementById("status").textContent = status;

    pressureLog.push({
      time: new Date().toISOString(),
      pressure: value
    });

    document.getElementById("logCount").textContent =
      pressureLog.length + " Records";

  }
  catch(error)
  {
    document.getElementById("status").textContent =
      "CONNECTION ERROR";
  }

  try
  {
    document.getElementById("time").textContent =
      "Time: " + await (await fetch("/time")).text();

    document.getElementById("date").textContent =
      "Date: " + await (await fetch("/date")).text();
  }
  catch(error){}
}

function downloadCSV()
{
  let csv = "Timestamp,Pressure Micron\n";

  pressureLog.forEach(row => {
    csv += row.time + "," + row.pressure + "\n";
  });

  let blob = new Blob([csv], {type:"text/csv"});
  let url = URL.createObjectURL(blob);

  let a = document.createElement("a");
  a.href = url;
  a.download = "pressure_log.csv";
  a.click();

  URL.revokeObjectURL(url);
}

function clearLog()
{
  if(confirm("Clear all logged pressure data?"))
  {
    pressureLog = [];
    document.getElementById("logCount").textContent = "0 Records";
  }
}

loadLimits();
update();
setInterval(update,1000);

</script>
</body>
</html>
)rawliteral";

  server.send(200, "text/html", page);
}

// ================= SETUP =================
void setup()
{
  Serial.begin(115200);

  Wire.begin();

  if (!ads.begin())
  {
    Serial.println("ADS1115 not detected!");
  }

  ads.setGain(GAIN_ONE);

  WiFi.begin(ssid, password);

  Serial.print("Connecting WiFi");

  while (WiFi.status() != WL_CONNECTED)
  {
    delay(500);
    Serial.print(".");
  }

  Serial.println();
  Serial.println(WiFi.localIP());

  if (MDNS.begin("myhome"))
  {
    Serial.println("http://myhome.local");
  }

  configTime(19800, 0, "pool.ntp.org", "time.google.com");

  server.on("/", handleRoot);
  server.on("/press", handlePressure);
  server.on("/setLimits", handleSetLimits);
  server.on("/time", handleTime);
  server.on("/date", handleDate);

  server.begin();

  Serial.println("Web server started");
}

// ================= LOOP =================
void loop()
{
  server.handleClient();

  updateSensor();

  delay(100);
}
