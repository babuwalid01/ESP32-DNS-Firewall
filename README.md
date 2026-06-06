# 🛡️ Bulletproof DNS Firewall v6.0.0 (Anti-Crash Stable)

A lightweight, high-performance, and ultra-low-cost ($<10 USD) network security device built with **ESP32** and an **SD Card Module**. It acts as a local DNS Sinkhole to filter internet traffic, blocking adult content, addictive online games, malware, and invasive analytics/telemetry tracking in real-time.

---

## 🎯 Our Ultimate Mission
> *"At the end of the day, the future of tomorrow's children is safe in our hands. We will ensure their secure and clean internet access!"*
> — **Walid Ul Islam**

---

## 🚀 Features
- **Zero-Crash Architecture:** Optimized using global `WiFiUDP` socket and `AsyncUDP` processing to prevent memory leaks and handle high concurrent traffic seamlessly.
- **Dynamic Local Filtering:** Reads blocked domains dynamically from a local `blacklist.txt` file stored on the SD card.
- **Dual-Layer Protection:** Routes safe legal traffic through *Cloudflare Families Secure DNS* (`1.1.1.3` & `1.0.0.3`) for secondary filtering.
- **Hardware Indicators:** - 🟢 **Green LED:** System status (Steady on when Wi-Fi is active).
  - 🟡 **Yellow LED:** Blinks during Wi-Fi connection phase.
  - 🔴 **Red LED:** Glows instantly when malware, adult content, or games are blocked.
  - 🔵 **Blue LED:** Processes data traffic and blinks as a system heartbeat indicator.
  - 💾 **On-board D2 LED:** Acts as an HDD indicator for SD Card Read/Write activity.
- **Live Monitoring Dashboard:** Responsive web-based admin interface showing real-time Wi-Fi RSSI strength, ESP32 core temperature, live NTP clock, SD Card connection status, and precise statistics (Total vs. Blocked requests).
- **Internal Sensor Logging:** Utilizes the ESP32's internal Hall-Effect (magnetic field) and internal temperature reading for deep system diagnostics.

---

## 🛠️ Hardware Setup & Wiring (Breadboard Layout)

This project runs completely on standalone microcontroller hardware without needing a Raspberry Pi or any expensive dedicated Linux server.

### Required Components:
1. ESP32 Development Board (NodeMCU / ESP32-WROOM-32)
2. Micro SD Card Module (SPI Interface) + MicroSD Card (Formatted to FAT32)
3. 4x External LEDs (Green, Yellow, Red, Blue) with appropriate resistors (e.g., 220Ω)
4. Connecting Wires & Breadboard

### Pin Mapping Guide:
| Component / LED | ESP32 GPIO Pin | Description |
| :--- | :--- | :--- |
| **LED GREEN** | GPIO 12 | Wi-Fi Connected (Steady) |
| **LED YELLOW** | GPIO 14 | Wi-Fi Connecting (Blinking) |
| **LED RED** | GPIO 27 | Content Blocked Alert |
| **LED BLUE** | GPIO 26 | Data Processing & Heartbeat |
| **Internal SD LED** | GPIO 2 | On-board D2 Pin (HDD Activity Indicator) |
| **SD Card CS** | GPIO 5 | Chip Select Pin for SPI Communication |
| **SD Card SCK** | GPIO 18 | SPI Clock |
| **SD Card MISO** | GPIO 19 | SPI Master In Slave Out |
| **SD Card MOSI** | GPIO 23 | SPI Master Out Slave In |

---

## 📁 SD Card Directory Structure

For the firewall to work properly, create a file named `blacklist.txt` in the root folder of your SD card. 

### `blacklist.txt` Format Example:
Add the domain names or keywords you want to block (one per line, lowercase). The system uses **Partial Matching**, so blocking `garena` will automatically drop `ff.garena.com` and all related subdomains.

```text
fb.gg
gaming
freefire
garena
pubg
pubgmobile
pornhub.com
xvideos.com
xnxx.com
crazygames.com
y8.com
poki.com
telemetry.microsoft.com
