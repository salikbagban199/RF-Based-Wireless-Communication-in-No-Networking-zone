#include <SPI.h>
#include <LoRa.h>

#define NSS 4
#define RST 5
#define DIO0 2
#define BUTTON 25

volatile uint8_t button_status = 0;
volatile bool button_changed = false;
volatile unsigned long last_press = 0;

void IRAM_ATTR ISR() {
  unsigned long now = millis();
  if (now - last_press > 250) {          // 250 ms debounce
    button_status = !button_status;
    button_changed = true;
    last_press = now;
  }
}

void setup() {
  Serial.begin(115200);
  delay(1000);

  pinMode(BUTTON, INPUT_PULLUP);
  attachInterrupt(BUTTON, ISR, FALLING);

  Serial.println("LoRa Sender");
  LoRa.setPins(NSS, RST, DIO0);

  while (!LoRa.begin(433E6)) {
    Serial.println(".");
    delay(500);
  }

  LoRa.setSyncWord(0xF1);
  LoRa.setTxPower(17);                   // max power for testing
  delay(100);                            // let radio settle

  Serial.println("=================================");
  Serial.println("LoRa successfully connected!");
  Serial.println("Frequency: 433 MHz | Sync: 0xF1");
  Serial.println("=================================");
}

void loop() {
  if (button_changed) {
    button_changed = false;

    const char* msg = button_status ? "on" : "off";

    Serial.print("Sending: ");
    Serial.println(msg);

    LoRa.beginPacket();
    LoRa.print(msg);
    int result = LoRa.endPacket();       // 1 = success, 0 = fail

    Serial.print("TX result: ");
    Serial.println(result);
    if (result == 0) {
      Serial.println("!! Transmission FAILED - check power/antenna");
    }
  }

  delay(10);
}
