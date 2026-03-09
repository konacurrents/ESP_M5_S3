#include "Defines.h"

#include <M5AtomS3.h>
#include <BLEDevice.h>
#include <BLEUtils.h>
#include <BLEScan.h>
#include <BLEAdvertisedDevice.h>

// BLE UUIDs
#define SERVICE_UUID        "B0E6A4BF-CCCC-FFFF-330C-0000000000F0"
#define CHARACTERISTIC_UUID "B0E6A4BF-CCCC-FFFF-330C-0000000000F1"

// BLE objects
BLEClient* pClient = nullptr;
BLERemoteCharacteristic* pRemoteCharacteristic = nullptr;
BLEAdvertisedDevice* targetDevice = nullptr;

// Connection state
bool connected = false;
bool doConnect = false;
bool doScan = false;
bool isScanning = false;

// Display status
String displayStatus = "Scanning";
bool showSent = false;
unsigned long sentDisplayTime = 0;
unsigned long lastScanTime = 0;

// Callback for when device is found
class MyAdvertisedDeviceCallbacks: public BLEAdvertisedDeviceCallbacks {
  void onResult(BLEAdvertisedDevice advertisedDevice) {
    Serial.print("BLE Advertised Device found: ");
    Serial.println(advertisedDevice.toString().c_str());

    // Check if this is the PTFeeder device
    if (advertisedDevice.haveName() && advertisedDevice.getName() == "PTFeeder") {
      Serial.println("Found PTFeeder!");
      BLEDevice::getScan()->stop();
      isScanning = false;
      targetDevice = new BLEAdvertisedDevice(advertisedDevice);
      doConnect = true;
      doScan = false;
    }
  }
};

// Callback for connection events
class MyClientCallback : public BLEClientCallbacks {
  void onConnect(BLEClient* pclient) {
    Serial.println("Connected to server");
    connected = true;
    displayStatus = "Connected";
    isScanning = false;
  }

  void onDisconnect(BLEClient* pclient) {
    Serial.println("Disconnected from server");
    connected = false;
    pRemoteCharacteristic = nullptr;
    displayStatus = "Scanning again";
    doScan = true;
    isScanning = false;
  }
};

// Connect to BLE server
bool connectToServer() {
  Serial.print("Forming a connection to ");
  Serial.println(targetDevice->getAddress().toString().c_str());

  // Clean up existing client if needed
  if (pClient != nullptr) {
    if (pClient->isConnected()) {
      pClient->disconnect();
    }
    // Don't delete, just reuse
  } else {
    pClient = BLEDevice::createClient();
    pClient->setClientCallbacks(new MyClientCallback());
  }

  // Connect to the remote BLE Server
  if (!pClient->connect(targetDevice)) {
    Serial.println(" - Connection failed!");
    return false;
  }
  Serial.println(" - Connected to server");

  // Obtain a reference to the service
  BLERemoteService* pRemoteService = pClient->getService(SERVICE_UUID);
  if (pRemoteService == nullptr) {
    Serial.print("Failed to find service UUID: ");
    Serial.println(SERVICE_UUID);
    pClient->disconnect();
    return false;
  }
  Serial.println(" - Found service");

  // Obtain a reference to the characteristic
  pRemoteCharacteristic = pRemoteService->getCharacteristic(CHARACTERISTIC_UUID);
  if (pRemoteCharacteristic == nullptr) {
    Serial.print("Failed to find characteristic UUID: ");
    Serial.println(CHARACTERISTIC_UUID);
    pClient->disconnect();
    return false;
  }
  Serial.println(" - Found characteristic");

  connected = true;
  displayStatus = "Connected";
  return true;
}

// Scan for BLE servers
void scanForDevices() {
  Serial.println("Starting BLE scan...");
  displayStatus = "Scanning";
  updateDisplay();

  BLEScan* pBLEScan = BLEDevice::getScan();
  pBLEScan->setAdvertisedDeviceCallbacks(new MyAdvertisedDeviceCallbacks());
  pBLEScan->setInterval(1349);
  pBLEScan->setWindow(449);
  pBLEScan->setActiveScan(true);

  // Clear any previous results
  pBLEScan->clearResults();

  isScanning = true;
  lastScanTime = millis();
  pBLEScan->start(5, false);
}

// Update display
void updateDisplay() {
  M5.Display.clear();
  M5.Display.setTextColor(WHITE);
  M5.Display.setTextSize(2.5);

  // Display "Remote" at top
  M5.Display.setCursor(8, 10);
  M5.Display.println("Remote");

  // Display status
  M5.Display.setCursor(8, 45);
  M5.Display.setTextSize(2);

  if (displayStatus == "Connected") {
    M5.Display.setTextColor(GREEN);
  } else {
    M5.Display.setTextColor(RED);
  }

  M5.Display.println(displayStatus);

  // Display "SENT" if flag is set
  if (showSent) {
    M5.Display.setCursor(8, 80);
    M5.Display.setTextColor(PURPLE);
    M5.Display.setTextSize(2.5);
    M5.Display.println("SENT");
  }
}

// Send 's' to server
void sendCommand() {
  if (connected && pRemoteCharacteristic != nullptr) {
    Serial.println("Sending 's' to server");
    pRemoteCharacteristic->writeValue("s", 1);

    // Show SENT message for 3 seconds
    showSent = true;
    sentDisplayTime = millis();
    updateDisplay();
  }
}

void setup() {
  auto cfg = M5.config();
  M5.begin(cfg);
  M5.Display.setRotation(0);
  M5.Display.setBrightness(100);

  Serial.begin(115200);
  Serial.println("Starting M5Stack Atom S3 BLE Client...");

  // Initialize BLE
  BLEDevice::init("AtomS3_Client");

  // Initial display
  updateDisplay();

  // Start scanning
  doScan = true;
}

void loop() {
  M5.update();

  // Handle connection attempt
  if (doConnect) {
    if (connectToServer()) {
      Serial.println("Successfully connected to PTFeeder");
    } else {
      Serial.println("Failed to connect to PTFeeder");
      // Clean up and try scanning again
      if (targetDevice != nullptr) {
        delete targetDevice;
        targetDevice = nullptr;
      }
      delay(1000); // Wait a bit before scanning again
      doScan = true;
    }
    doConnect = false;
    updateDisplay();
  }

  // Handle scanning - start or restart scan
  if (doScan && !isScanning) {
    scanForDevices();
    doScan = false;
  }

  // If not connected and not currently scanning, check if we need to restart scan
  // Restart scan every 6 seconds if still searching
  if (!connected && !doConnect && isScanning && (millis() - lastScanTime >= 6000)) {
    Serial.println("Scan timeout - restarting scan...");
    BLEDevice::getScan()->stop();
    isScanning = false;
    doScan = true;
  }

  // Check for button press (screen touch on Atom S3)
  if (M5.BtnA.wasPressed()) {
    Serial.println("Button pressed!");
    if (connected) {
      sendCommand();
    } else {
      Serial.println("Not connected - cannot send command");
    }
  }

  // Check connection status periodically
  if (connected && pClient != nullptr && !pClient->isConnected()) {
    Serial.println("Connection lost - cleaning up");
    connected = false;
    pRemoteCharacteristic = nullptr;
    displayStatus = "Scanning again";

    // Clean up target device
    if (targetDevice != nullptr) {
      delete targetDevice;
      targetDevice = nullptr;
    }

    doScan = true;
    updateDisplay();
  }

  // Clear "SENT" message after 3 seconds
  if (showSent && (millis() - sentDisplayTime >= 3000)) {
    showSent = false;
    updateDisplay();
  }

  delay(100);
}
