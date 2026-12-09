#include <Arduino.h>

// Logika harga, kredit, pemilihan slot, dan motor dijalankan oleh chip Wokwi.
// Arduino hanya memantau sensor DROP dan TAKE melalui Serial Monitor.
const uint8_t PIN_DROP = 12;
const uint8_t PIN_TAKE = 13;

int terjual = 0;
bool prevDrop = false;
bool prevTake = false;

void setup() {
  Serial.begin(9600);
  pinMode(PIN_DROP, INPUT);
  pinMode(PIN_TAKE, INPUT);
  Serial.println(F("Monitor vending siap. Masukkan uang lalu pilih slot."));
}

void loop() {
  bool drop = digitalRead(PIN_DROP);
  bool take = digitalRead(PIN_TAKE);

  if (drop && !prevDrop) {
    terjual++;
    Serial.print(F("Produk keluar. Total terjual: "));
    Serial.println(terjual);
  }
  if (take && !prevTake) Serial.println(F("Ada produk di laci."));
  if (!take && prevTake) Serial.println(F("Produk sudah diambil."));

  prevDrop = drop;
  prevTake = take;
}
