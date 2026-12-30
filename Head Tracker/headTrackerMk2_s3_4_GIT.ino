#include <Wire.h>
#include <SparkFun_BNO08x_Arduino_Library.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <WiFiUdp.h>
#include <WebSocketsServer.h>
#include "driver/rtc_io.h"
#include "esp_sleep.h"
#include <ArduinoOTA.h>

#define I2C_SDA 8
#define I2C_SCL 9
#define BNO08X_INT 2
#define BNO08X_RST 1
#define ADC_PIN GPIO_NUM_4
#define ADCSCALE 4.01/1.98
char sketchName[256];
char adcBuff[20];
String ssid = "SoundSceneCreator";
String password = "************";
IPAddress local_IP(192, 168, 4, 3);
IPAddress gateway(192, 168, 4, 1);
IPAddress tempAddr;
IPAddress udpAddr;
const int udpPort = 33782;
float yaw = 0.0;
const int watchdogPeriod = 600; 
const int watchdogLimit = 5;
const int samplePeriod = 50; // millisecs
int watchdogCount = 0;
int oldMillis = 0;
float oldYaw = 0;
const float yawThresh = 2.0;
int sleepCount = 0;
float trackVolts = 0;
long rssi = 0;


BNO08x myIMU;
WiFiUDP udp;



void initWiFi() 
{
  if (!WiFi.config(local_IP, gateway)) {
    Serial.println("STA Failed to configure");}
  WiFi.begin(ssid, password);
  Serial.print("Connecting to WiFi ..");
  while (WiFi.status() != WL_CONNECTED) {
    Serial.print('.');
    delay(500);
  }
  Serial.println("WiFi connected");
  delay(1000);
  tempAddr = gateway;
  udpAddr = IPAddress(tempAddr[0],tempAddr[1],tempAddr[2],255);
}

void setup() 
{
  pinMode(ADC_PIN,INPUT);
  analogReadResolution(12); 
  analogSetAttenuation(ADC_11db);
  //esp_deep_sleep_enable_gpio_wakeup(1 << WAKEUP_PIN, ESP_GPIO_WAKEUP_GPIO_LOW);
  WiFi.mode(WIFI_OFF);
  Serial.begin(115200);
  delay(500);
  initWiFi();
  Wire.begin(I2C_SDA, I2C_SCL);
  Wire.setClock(100000);
  delay(1200);
  if (!myIMU.begin(0x4B, Wire, BNO08X_INT, BNO08X_RST)) 
  {
    Serial.println("BNO08x not detected.");
    while (1);
  }
  Serial.println("BNO08x Found!");
  delay(200);

  setReports();

  delay(100);
  udp.begin(udpPort);
  ArduinoOTA.begin();
}

void setReports(void)
{
Serial.println("Setting desired reports");
  if (myIMU.enableRotationVector() == true) 
  {
    Serial.println(F("Rotation vector enabled"));
    Serial.println(F("Output in form i, j, k, real, accuracy"));
  } else 
  {
    Serial.println("Could not enable rotation vector");
  }
}

void printDebugLogLine(const char* function)
{
  snprintf(sketchName, sizeof(sketchName), "%s",__FILE__);
}
char strBuff[40];

void loop() 
{
   ArduinoOTA.handle();
  if (millis() - oldMillis > samplePeriod) 
  {
    trackVolts = analogReadMilliVolts(ADC_PIN);
    rssi = WiFi.RSSI();
    if(++watchdogCount > watchdogPeriod)
    {
      watchdogCount = 0;
      if(++sleepCount > 500)
      {
        Serial.println("Watchdog timeout");
        myIMU.enableGameRotationVector(0);
        myIMU.modeSleep();
        Serial.flush();
        delay(100);
        esp_deep_sleep_start();
      }
    } 
    if (abs(yaw - oldYaw) > yawThresh) sleepCount = 0;
    oldYaw = yaw;
    oldMillis = millis();
  } 
  

  if (myIMU.wasReset()) 
  {
    Serial.println("Sensor reset occurred");
    myIMU.enableGameRotationVector(25);
  }
  if (myIMU.getSensorEvent() == true) 
  {
    if (myIMU.getSensorEventID() == SENSOR_REPORTID_GAME_ROTATION_VECTOR) 
    {
      yaw = myIMU.getYaw() * 180.0 / PI;
      snprintf(strBuff,sizeof(strBuff),"%06.1f %1.2f,%03d",yaw,ADCSCALE * trackVolts/1000,rssi);
      Serial.println(strBuff);
      udp.beginPacket(udpAddr,udpPort);
      udp.print(strBuff);
      udp.endPacket();
    }
  }
  int packetSize = udp.parsePacket();
  if (packetSize) 
  {
    char packetBuffer[10];
    int len = udp.read(packetBuffer, 10);
    if (len > 0) packetBuffer[len] = 0; // Null-terminate
    if(packetBuffer[0] == 'R' &&  packetBuffer[1] == 'E') 
    {
      myIMU.softReset();
    }
  }
}