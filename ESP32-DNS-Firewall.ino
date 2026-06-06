#include <WiFi.h>
#include <AsyncUDP.h>
#include <WebServer.h>
#include <SPI.h>
#include <SD.h>
#include "time.h"

// ৪টি এক্সটার্নাল এলইডি ইন্ডিকেটর পিন
const int LED_GREEN  = 12;  // ওয়াইফাই সচল থাকলে স্থায়ী জ্বলবে
const int LED_YELLOW = 14;  // ওয়াইফাই কানেক্ট হওয়ার সময় ব্লিংক করবে
const int LED_RED    = 27;  // গেম বা ক্ষতিকর অ্যাডাল্ট কন্টেন্ট挡 হলে জ্বলবে
const int LED_BLUE   = 26;  // ডাটা প্রসেস এবং হার্টবিট ইন্ডিকেটর

// অন-বোর্ড ডি২ (GPIO 2) এলইডি - মেমোরি কার্ড রিড/রাইট ইন্ডিকেটর (HDD LED)
const int LED_INTERNAL_SD = 2; 

const unsigned int DNS_PORT = 53;
const int chipSelect = 5; // SD কার্ডের CS পিন

AsyncUDP udpServer;
WebServer webServer(80);

// লিঙ্কার এরর সমাধান এবং গ্লোবাল সকেট স্টেবিলিটির জন্য WiFiUDP
WiFiUDP udpClient; 

// === ক্লাউডফ্লেয়ার অ্যাডাল্ট + ম্যালওয়্যার ফিল্টারিং আইপি ===
IPAddress safeDNS(1, 1, 1, 3);         // Primary DNS
IPAddress secondaryDNS(1, 0, 0, 3);    // Secondary DNS

const String DEVELOPER_NAME = "Walid Ul Islam (Self-Educated)";
// আপনার নতুন এবং আপডেটেড অফিশিয়াল ভার্সন নাম্বার
const String PROJECT_VERSION = "v6.0.0 (Anti-Crash Stable)";

// NTP সার্ভার সেটিংস (বাংলাদেশ টাইমজোন GMT+6)
const char* ntpServer = "pool.ntp.org";
const long  gmtOffset_sec = 6 * 3600; 
const int   daylightOffset_sec = 0;   

// লাইভ ট্রাফিক কাউন্টার
volatile unsigned long totalRequests = 0;
volatile unsigned long blockedRequests = 0;

unsigned long lastHeartbeat = 0;
unsigned long blueLogTimer = 0;
unsigned long redLogTimer = 0;     
bool blueIsActive = false;
bool redIsActive = false;           
int lastResetDay = -1; 

#ifdef __cplusplus
extern "C" {
#endif
uint8_t temprature_sens_read();
#ifdef __cplusplus
}
#endif

float getChipTemperatureC() {
  uint8_t raw_temp = temprature_sens_read();
  if(raw_temp == 0) return 0.0; 
  return (raw_temp - 32) / 1.8;
}

String getLiveTimeString() {
  struct tm timeinfo;
  if(!getLocalTime(&timeinfo)){
    return "Time Sync Error";
  }
  char timeStringBuff[50];
  strftime(timeStringBuff, sizeof(timeStringBuff), "%d-%b-%Y %I:%M:%S %p", &timeinfo);
  return String(timeStringBuff);
}

// মেমোরি কার্ডের লাইভ অবস্থা পরীক্ষা করার ফাংশন
bool checkSDCardStatus() {
  File root = SD.open("/");
  if (root) {
    root.close();
    return true; 
  }
  
  SD.end();
  if (SD.begin(chipSelect)) {
    return true; 
  }
  return false; 
}

void logBlockedDomainToSD(String domain, String timestamp) {
  digitalWrite(LED_INTERNAL_SD, HIGH); 
  
  File logFile = SD.open("/dns_log.txt", FILE_WRITE);
  if (logFile) {
    logFile.print('[');
    logFile.print(timestamp);
    logFile.print(F("] BLOCKED: "));
    logFile.println(domain);
    logFile.close();
    Serial.println(F("--> [SD LOG SUCCESS]: Saved block history to dns_log.txt"));
  } else {
    Serial.println(F("--> [SD LOG ERROR]: Failed to open dns_log.txt for writing!"));
  }
  
  digitalWrite(LED_INTERNAL_SD, LOW); 
}

void checkAndResetAtMidnight() {
  struct tm timeinfo;
  if(getLocalTime(&timeinfo)){
    if(timeinfo.tm_hour == 0 && timeinfo.tm_min == 1) {
      if(lastResetDay != timeinfo.tm_mday) { 
        totalRequests = 0;
        blockedRequests = 0;
        lastResetDay = timeinfo.tm_mday; 
        Serial.println(F("--> [AUTO RESET]: Counters Reset to 0 at 00:01 AM!"));
      }
    }
  }
}

bool isDomainBlocked(String requestedDomain) {
  digitalWrite(LED_INTERNAL_SD, HIGH); 
  
  requestedDomain.toLowerCase();
  requestedDomain.trim();

  if (!SD.exists("/blacklist.txt")) {
    digitalWrite(LED_INTERNAL_SD, LOW);
    return true; 
  }

  File configFile = SD.open("/blacklist.txt", FILE_READ);
  if (!configFile) {
    digitalWrite(LED_INTERNAL_SD, LOW); 
    return true; 
  }

  bool blocked = false;

  while (configFile.available()) {
    String line = configFile.readStringUntil('\n');
    line.trim(); 
    line.toLowerCase();
    
    if (line.length() > 0 && requestedDomain.indexOf(line) >= 0) {
      blocked = true;
      break; 
    }
    delayMicroseconds(30); 
  }
  configFile.close();

  digitalWrite(LED_INTERNAL_SD, LOW); 
  return blocked;
}

void handleRoot() {
  if (!webServer.authenticate("WALID", "1988") && !webServer.authenticate("walid", "1988")) {
    return webServer.requestAuthentication();
  }

  long rssi = WiFi.RSSI();
  int signalBars = 0;
  String barColor = "#ef4444"; 
  
  if (rssi >= -50) { signalBars = 5; barColor = "#10b981"; }
  else if (rssi >= -60) { signalBars = 4; barColor = "#10b981"; }
  else if (rssi >= -70) { signalBars = 3; barColor = "#eab308"; }
  else if (rssi >= -80) { signalBars = 2; barColor = "#eab308"; }
  else if (rssi >= -90) { signalBars = 1; barColor = "#ef4444"; }
  else { signalBars = 0; barColor = "#ef4444"; }

  String currentDateTime = getLiveTimeString();
  float tempC = getChipTemperatureC();
  float tempF = (tempC * 1.8) + 32;

  bool sdStatus = checkSDCardStatus();

  String html = F("<!DOCTYPE html><html><head><meta charset='UTF-8'><meta name='viewport' content='width=device-width, initial-scale=1'>");
  html += F("<title>Firewall Dashboard</title>");
  html += F("<style>");
  html += F("body { font-family: 'Segoe UI', Arial, sans-serif; background-color: #0f172a; color: #f8fafc; margin: 0; padding: 20px; text-align: center; }");
  html += F(".container { max-width: 600px; margin: auto; background: #1e293b; padding: 25px; border-radius: 12px; box-shadow: 0 4px 15px rgba(0,0,0,0.5); border: 1px solid #334155; }");
  html += F("h1 { color: #38bdf8; margin-bottom: 5px; font-size: 24px; }");
  html += F(".version { color: #94a3b8; font-size: 14px; margin-bottom: 15px; }");
  html += F(".clock-container { background: #0f172a; padding: 10px; border-radius: 8px; margin-bottom: 15px; border: 1px solid #3b82f6; font-size: 16px; font-weight: bold; color: #38bdf8; letter-spacing: 0.5px; }");
  
  html += F(".sd-container { background: #0f172a; padding: 12px; border-radius: 8px; margin-bottom: 15px; border: 1px solid ");
  html += String(sdStatus ? "#10b981" : "#ef4444");
  html += F("; font-size: 15px; font-weight: bold; color: ");
  html += String(sdStatus ? "#10b981" : "#ef4444");
  html += F("; text-align: center; }");

  html += F(".signal-container { display: flex; align-items: center; justify-content: center; background: #0f172a; padding: 12px; border-radius: 8px; margin-bottom: 20px; border: 2px solid #10b981; }");
  html += F(".signal-text { font-size: 14px; margin-right: 15px; font-weight: 500; color: #cbd5e1; }");
  html += F(".signal-dbm { font-weight: bold; color: "); html += barColor; html += F("; }");
  html += F(".signal-bars { display: flex; align-items: flex-end; width: 40px; height: 24px; }");
  html += F(".bar { width: 5px; margin-right: 2px; background-color: #334155; border-radius: 1px; transition: background-color 0.3s; }");
  html += F(".bar1 { height: 20%; } .bar2 { height: 40%; } .bar3 { height: 60%; } .bar4 { height: 80%; } .bar5 { height: 100%; }");
  html += F(".active { background-color: "); html += barColor; html += F(" !important; }"); 
  html += F(".stat-container { display: flex; justify-content: space-between; gap: 6px; margin: 20px 0; width: 100%; }");
  html += F(".card { background: #0f172a; padding: 10px 2px; border-radius: 8px; flex: 1; border: 1px solid #475569; text-align: center; min-width: 0; }");
  html += F(".card h3 { margin: 0; color: #94a3b8; font-size: 11px; font-weight: 600; }");
  html += F(".card p { margin: 5px 0 0 0; font-size: 18px; font-weight: bold; color: #f1f5f9; }");
  html += F(".total-count { color: #5c9eff !important; }");
  html += F(".legal-count { color: #10b981 !important; }"); 
  html += F(".blocked-count { color: #ef4444 !important; }");
  html += F(".dns-info { background: #334155; padding: 12px; border-radius: 6px; text-align: left; font-size: 14px; margin-top: 15px; margin-bottom: 20px; line-height: 1.6; }");
  html += F(".temp-box { background: #0f172a; border: 1px solid #ef4444; text-align: center; padding: 12px; border-radius: 8px; margin-bottom: 20px; }");
  html += F(".btn-group { display: flex; justify-content: center; gap: 10px; margin-top: 5px; }");
  html += F(".btn-reset { display: inline-block; background: #475569; color: white; border: none; padding: 8px 16px; font-size: 13px; font-weight: bold; border-radius: 6px; cursor: pointer; text-decoration: none; transition: background 0.2s; }");
  html += F(".btn-reset:hover { background: #334155; }");
  html += F(".btn-shutdown { background: #ef4444 !important; }");
  html += F(".btn-shutdown:hover { background: #b91c1c !important; }");
  html += F(".footer { margin-top: 25px; font-size: 13px; color: #64748b; border-top: 1px solid #334155; padding-top: 15px; }");
  html += F(".dev-name { color: #10b981; font-weight: bold; }");
  html += F("</style>");
  html += F("<script>setInterval(function(){ location.reload(); }, 3000);</script>");
  html += F("</head><body>");
  html += F("<div class='container'><h1>Bulletproof DNS Firewall</h1>");
  html += F("<div class='version'>System Version: "); html += PROJECT_VERSION; html += F("</div>");
  html += F("<div class='clock-container'>🕒 System Time: "); html += currentDateTime; html += F("</div>");
  
if (sdStatus) {
  html += F("<div class='sd-container'>");
  html += F("<svg viewBox='0 0 24 24' width='20' height='20' fill='currentColor' style='vertical-align: middle; margin-right: 8px; display: inline-block;'>");
  html += F("<path d='M18 2H10L6 6v14a2 2 0 0 0 2 2h10a2 2 0 0 0 2-2V4a2 2 0 0 0-2-2zM9 4h1v4H9V4zm2 0h1v4h-1V4zm2 0h1v4h-1V4zm2 0h1v4h-1V4z'/>");
  html += F("</svg>");
  html += F("SD Card: Connected & Active</div>");
} else {
  html += F("<div class='sd-container' style='border-color: #ef4444; color: #ef4444;'>");
  html += F("<span style='margin-right: 8px;'>⚠️</span>SD Card: Disconnected / Error!</div>");
}

  html += F("<div class='signal-container'><div class='signal-text'>📶 Wi-Fi Signal: <span class='signal-dbm'>"); html += String(rssi); html += F(" dBm</span></div>");
  html += F("<div class='signal-bars'>");
  html += F("<div class='bar bar1 "); html += String(signalBars >= 1 ? "active" : ""); html += F("'></div>");
  html += F("<div class='bar bar2 "); html += String(signalBars >= 2 ? "active" : "") + F("'></div>");
  html += F("<div class='bar bar3 "); html += String(signalBars >= 3 ? "active" : "") + F("'></div>");
  html += F("<div class='bar bar4 "); html += String(signalBars >= 4 ? "active" : "") + F("'></div>");
  html += F("<div class='bar bar5 "); html += String(signalBars >= 5 ? "active" : "") + F("'></div>");
  html += F("</div></div>");
  html += F("<div class='temp-box'><strong style='color: #ef4444; font-size: 13px; display: block; margin-bottom: 5px;'>🔥 ESP32 CORE TEMPERATURE:</strong>");
  html += F("<span style='color: #fff; font-size: 16px; font-weight: bold;'>");
  html += String(tempC, 1); html += F(" °C &nbsp;&nbsp;|&nbsp;&nbsp; "); html += String(tempF, 1); html += F(" °F</span></div>");
  html += F("<div class='stat-container'>");
  html += F("<div class='card'><h3>Total Requests</h3><p class='total-count'>"); html += String(totalRequests); html += F("</p></div>");
  html += F("<div class='card'><h3>Legal Content</h3><p class='legal-count'>"); html += String(totalRequests - blockedRequests); html += F("</p></div>");
  html += F("<div class='card'><h3>Blocked Content</h3><p class='blocked-count'>"); html += String(blockedRequests); html += F("</p></div>");
  html += F("</div>");
  html += F("<div class='dns-info' style='border: 1px solid #38bdf8; text-align: center; padding: 18px; line-height: 1.6;'>");
  html += F("<span style='font-size: 20px;'>🛡️✨</span><br><strong style='color: #38bdf8; font-size: 15px; display: block; margin-bottom: 8px;'>🎯 Our Ultimate Mission:</strong>");
  html += F("<span style='color: #e2e8f0; font-style: italic; font-size: 14px; display: block; letter-spacing: 0.3px;'>");
  html += F("\"At the end of the day, the future of tomorrow's children is safe in our hands. We will ensure their secure and clean internet access!\"</span></div>");
  html += F("<div class='btn-group'><a href='/reset_counter' class='btn-reset'>🔄 Manual Reset</a>");
  html += F("<a href='/shutdown' onclick=\"return confirm('Are you sure you want to shutdown safely?')\" class='btn-reset btn-shutdown'>🛑 Safely Shutdown</a></div>");
  html += F("<div class='footer'>Developed by: <span class='dev-name'>"); html += DEVELOPER_NAME; html += F("</span></div></div></body></html>");
  
  webServer.send(200, "text/html", html);
}

void handleReset() {
  if (!webServer.authenticate("YOUR_ADMIN_USERNAME", "YOUR_ADMIN_PASSWORD")) {
    return webServer.requestAuthentication();
  }
  totalRequests = 0;   
  blockedRequests = 0;  
  webServer.sendHeader("Location", "/");
  webServer.send(303, "text/plain", "Counters Reset Successfully!");
}

void handleShutdown() {
  if (!webServer.authenticate("YOUR_ADMIN_USERNAME", "YOUR_ADMIN_PASSWORD")) {
    return webServer.requestAuthentication();
  }
  
  String msg = F("<html><body style='background:#0f172a;color:#ef4444;text-align:center;padding-top:50px;font-family:Arial;'>");
  msg += F("<h1>System Safely Shut Down!</h1><p style='color:#cbd5e1;'>You can now safely unplug the power cable.</p></body></html>");
  webServer.send(200, "text/html", msg);
  
  delay(1000);
  SD.end(); 
  WiFi.disconnect(true);
  
  digitalWrite(LED_GREEN, LOW);
  digitalWrite(LED_BLUE, LOW);
  digitalWrite(LED_INTERNAL_SD, LOW); 
  digitalWrite(LED_RED, HIGH); 
  
  Serial.println(F("--> [SAFE SHUTDOWN]: SD Card closed. Safe to unplug power."));
  ESP.deepSleep(0); 
}

void setup() {
  Serial.begin(115200);
  
  pinMode(LED_GREEN, OUTPUT);
  pinMode(LED_YELLOW, OUTPUT);
  pinMode(LED_RED, OUTPUT);
  pinMode(LED_BLUE, OUTPUT);
  pinMode(LED_INTERNAL_SD, OUTPUT); 

  digitalWrite(LED_GREEN, LOW);
  digitalWrite(LED_RED, LOW);
  digitalWrite(LED_BLUE, LOW);
  digitalWrite(LED_INTERNAL_SD, LOW);

  WiFi.begin("YOUR_WIFI_SSID", "YOUR_WIFI_PASSWORD");
  
  while (WiFi.status() != WL_CONNECTED) {
    digitalWrite(LED_YELLOW, HIGH);   delay(250);
    digitalWrite(LED_YELLOW, LOW);    delay(250);
    Serial.print(".");
  }
  
  Serial.println(F("\n=== Bulletproof DNS Server Ready ==="));
  Serial.print(F("Server IP: "));
  Serial.println(WiFi.localIP());
  
  digitalWrite(LED_GREEN, HIGH); 

  if (!SD.begin(chipSelect)) {
    Serial.println(F("--> [ERROR]: SD Card Mount Failed!"));
  } else {
    Serial.println(F("--> [SUCCESS]: SD Card Mounted Successfully!"));
    if(!SD.exists("/dns_log.txt")) {
      File f = SD.open("/dns_log.txt", FILE_WRITE);
      if(f) f.close();
    }
  }

  configTime(gmtOffset_sec, daylightOffset_sec, ntpServer);

  webServer.on("/", handleRoot);
  webServer.on("/reset_counter", handleReset); 
  webServer.on("/shutdown", handleShutdown); 
  webServer.begin();

  // গ্লোবাল সকেট কানেকশনটি ব্যাকগ্রাউন্ডে রেডি রাখা হলো (Memory Leak Protection)
  udpClient.begin(DNS_PORT + 1);

  if(udpServer.listen(DNS_PORT)) {
    udpServer.onPacket([](AsyncUDPPacket packet) {
      uint8_t* packetBuffer = packet.data();
      size_t packetSize = packet.length();
      if (packetSize < 12) return;
      
      totalRequests++; 
      
      String requestedDomain = "";
      int i = 12; 
      while (i < packetSize && packetBuffer[i] > 0) {
        int len = packetBuffer[i];
        if (i + len + 1 > packetSize) break; 
        for (int j = 0; j < len; j++) {
          char c = (char)packetBuffer[i + 1 + j];
          if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_') {
            requestedDomain += c;
          }
        }
        i += len + 1;
        if (i < packetSize && packetBuffer[i] > 0) requestedDomain += ".";
      }
      
      if (requestedDomain.length() > 0) {
        if (isDomainBlocked(requestedDomain)) {
          blockedRequests++; 
          
          digitalWrite(LED_RED, HIGH);
          redLogTimer = millis();
          redIsActive = true;
          
          Serial.print(F("--> [BLOCKED LOCAL]: "));
          Serial.println(requestedDomain);
          
          logBlockedDomainToSD(requestedDomain, getLiveTimeString());
          
          uint8_t response[512];
          memcpy(response, packetBuffer, packetSize);
          response[2] = 0x81; response[3] = 0x80; response[6] = 0x00; response[7] = 0x01; 
          int p = packetSize;
          response[p++] = 0xc0; response[p++] = 0x0c;             
          // আইপি এড্রেস 0.0.0.0 রিটার্ন করে সাইট ব্লক করা
          response[p++] = 0x00; response[p++] = 0x01;             
          response[p++] = 0x00; response[p++] = 0x01;             
          response[p++] = 0x00; response[p++] = 0x00; response[p++] = 0x00; response[p++] = 0x3c; 
          // ডেটা সাইজ ৪ বাইট
          response[p++] = 0x00; response[p++] = 0x04;             
          response[p++] = 0; response[p++] = 0; response[p++] = 0; response[p++] = 0; 
          
          packet.write(response, p);
        } 
        else {
          digitalWrite(LED_BLUE, HIGH); 
          blueLogTimer = millis();
          blueIsActive = true;
          
          // গ্লোবালি ব্যাকগ্রাউন্ড সকেটে ক্লাউডফ্লেয়ারের কাছে ডেটা রিকোয়েস্ট পাঠানো
          udpClient.beginPacket(safeDNS, 53);
          udpClient.write(packetBuffer, packetSize);
          udpClient.endPacket();
          
          int replySize = 0;
          int timeout = 0;
          
          // delay(1) এর পরিবর্তে মাইক্রো-সেকেন্ড টাইমিং ব্যবহার করে WDT ক্র্যাশ এড়ানো হলো
          while (!replySize && timeout < 60) { 
            replySize = udpClient.parsePacket();
            if(!replySize) {
              delayMicroseconds(500); 
              timeout++;
            }
          }
          
          if (!replySize) {
            Serial.println(F("--> [PRIMARY DNS TIMEOUT]: Switching to Secondary DNS..."));
            udpClient.beginPacket(secondaryDNS, 53);
            udpClient.write(packetBuffer, packetSize);
            udpClient.endPacket();
            
            timeout = 0;
            while (!replySize && timeout < 60) {
              replySize = udpClient.parsePacket();
              if(!replySize) {
                delayMicroseconds(500);
                timeout++;
              }
            }
          }
          
          if (replySize) {
            uint8_t replyBuffer[512];
            int readSize = udpClient.read(replyBuffer, 512);
            if(readSize > 0) {
              packet.write(replyBuffer, readSize);
            }
          }
          // এখানে সকেটটি স্টপ (.stop()) করা যাবে না, সকেট ব্যাকগ্রাউন্ডে পরবর্তী ট্রাফিকের জন্য ওপেন থাকবে
        }
      }
    });
  }
}

void loop() {
  webServer.handleClient();
  checkAndResetAtMidnight();

  if (blueIsActive && (millis() - blueLogTimer > 100)) {
    digitalWrite(LED_BLUE, LOW);
    blueIsActive = false;
  }

  if (redIsActive && (millis() - redLogTimer > 1500)) {
    digitalWrite(LED_RED, LOW);
    redIsActive = false;
  }

  if (!blueIsActive && !redIsActive && (millis() - lastHeartbeat > 1500)) {
    digitalWrite(LED_BLUE, HIGH);
    delay(40); 
    digitalWrite(LED_BLUE, LOW);
    lastHeartbeat = millis();
  }
  
  yield(); 
}
