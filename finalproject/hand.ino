#include <WiFi.h>
#include <esp_now.h>
#include <ESP32Servo.h>

typedef struct {
  uint32_t opcode;
} msg_t;

volatile bool jumpReceived = false;

Servo myServo;
int servoPin = 14;
const int downAngle = 0;
const int upAngle = 20; 

// quickly cause servo to dip down to a lower angle to simulate a key press
void tapServo() {
  myServo.write(downAngle);
  delay(150);
  myServo.write(upAngle);
}

// receive message from jump controller and decipher opcode
void onReceive(const esp_now_recv_info_t *info, const uint8_t *data, int len) {
  if (len != sizeof(msg_t)) return;
  msg_t msg;
  memcpy(&msg, data, sizeof(msg));
  if (msg.opcode == 1) {
    jumpReceived = true;
  } else if (msg.opcode == 0) {
    // TODO: handle duck
  }
  
}

void setup() {
  Serial.begin(115200);

  WiFi.mode(WIFI_STA);

  esp_now_init();
  esp_now_register_recv_cb(onReceive);

  myServo.attach(servoPin);
}

void loop() {
  
  // handle the jump by calling tapServo() once
  if (jumpReceived) {
    jumpReceived = false;
    Serial.println("received jump");
    tapServo();
  }
}