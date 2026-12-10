#include <Wire.h>
#include <Adafruit_MPU6050.h>
#include <Adafruit_Sensor.h>
#include <WiFi.h>
#include <esp_now.h>

Adafruit_MPU6050 mpu;

const float TAKEOFF_VELOCITY = 1.2; // upward speed in m/s that counts as a jump
const float CALM_LOW  = 0.8; // lower bound for calm g
const float CALM_HIGH = 1.2; // upper bound for calm g
const unsigned long CALM_MS     = 50; // ms that it must be calm for to rearm
const unsigned long COOLDOWN_MS = 500; // min cooldown between jumps
const unsigned long SAMPLE_MS   = 5; // ms gap between every reading
const float GRAVITY_ALPHA = 0.02;
const float VELOCITY_DECAY = 0.9; // pulls speed back to 0 while calm, so errors don't build up

const int SDA_PIN = 2;
const int SCL_PIN = 1;

uint8_t broadcastAddr[] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF}; // send to any receiver

//
typedef struct {
  uint32_t opcode; // where 1 means jump and 0 means duck (if I end up implementing duck)
} msg_t;

msg_t msg = {1};

bool armed = true;
unsigned long triggerTime = 0;
unsigned long calmSince   = 0;
unsigned long lastSample  = 0;
float gx = 0, gy = 0, gz = 0; // vector that points up, set during calibration
float velocity = 0; // estimated vertical speed in m/s (+ = moving up, - = moving down)

void setup() {
  Serial.begin(115200);
  Wire.begin(SDA_PIN, SCL_PIN);

  mpu.begin();
  mpu.setAccelerometerRange(MPU6050_RANGE_8_G);
  mpu.setFilterBandwidth(MPU6050_BAND_44_HZ);

  // calibration phase for 500 ms
  for (int i = 0; i < 100; i++) {
    sensors_event_t a, g, temp;
    mpu.getEvent(&a, &g, &temp);
    gx += a.acceleration.x / 100;
    gy += a.acceleration.y / 100;
    gz += a.acceleration.z / 100;
    delay(5);
  }

  WiFi.mode(WIFI_STA);
  esp_now_init();
  esp_now_peer_info_t peer = {};
  memcpy(peer.peer_addr, broadcastAddr, 6);
  esp_now_add_peer(&peer);

  Serial.println("Ready");
}

void jump() {
  Serial.println("jump");
  armed = false;
  triggerTime = millis();
  calmSince = 0;

  esp_now_send(broadcastAddr, (uint8_t *)&msg, sizeof(msg));
}

void loop() {
  unsigned long now = millis();
  if (now - lastSample < SAMPLE_MS) return;
  float dt = (now - lastSample) / 1000.0;
  lastSample = now;

  sensors_event_t a, g, temp;
  mpu.getEvent(&a, &g, &temp);

  float mag = sqrt(a.acceleration.x * a.acceleration.x + a.acceleration.y * a.acceleration.y + a.acceleration.z * a.acceleration.z) / 9.80665;
  
  float gmag = sqrt(gx * gx + gy * gy + gz * gz); // gravity magnitude
  float upAccel = (a.acceleration.x * gx + a.acceleration.y * gy + a.acceleration.z * gz) / gmag - gmag;
  velocity += upAccel * dt;

  if (armed) {
    if (velocity > TAKEOFF_VELOCITY) {
      jump();
    } else if (mag > CALM_LOW && mag < CALM_HIGH) { // only update "up" when not moving much
      gx += GRAVITY_ALPHA * (a.acceleration.x - gx);
      gy += GRAVITY_ALPHA * (a.acceleration.y - gy);
      gz += GRAVITY_ALPHA * (a.acceleration.z - gz);
      velocity *= VELOCITY_DECAY;
    }
  } else {
    if (mag > CALM_LOW && mag < CALM_HIGH) {
      if (calmSince == 0) calmSince = now;
      if (now - calmSince >= CALM_MS && now - triggerTime >= COOLDOWN_MS) {
        Serial.println("armed");
        armed = true;
        velocity = 0;
      }
    } else {
      calmSince = 0;
    }
  }
}