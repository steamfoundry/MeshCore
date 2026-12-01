#include <Arduino.h>
#include "target.h"
#include <helpers/ArduinoHelpers.h>

#ifdef DISPLAY_CLASS
  DISPLAY_CLASS display;
  MomentaryButton user_btn(PIN_USER_BTN, 1000, true, true);
#endif

XiaoNrf52Board board;

RADIO_CLASS radio = new Module(P_LORA_NSS, P_LORA_DIO_1, P_LORA_RESET, P_LORA_BUSY, SPI);

WRAPPER_CLASS radio_driver(radio, board);

VolatileRTCClock fallback_clock;
AutoDiscoverRTCClock rtc_clock(fallback_clock);

EnvironmentSensorManager sensors;

bool radio_init() {
  rtc_clock.begin(Wire);
 
  MESH_DEBUG_PRINTLN("SX1262 pins:");
  MESH_DEBUG_PRINTLN("  PIN_USER_BTN  = %d", PIN_USER_BTN);
  MESH_DEBUG_PRINTLN("  NSS   = %d", P_LORA_NSS);
  MESH_DEBUG_PRINTLN("  DIO1  = %d", P_LORA_DIO_1);
  MESH_DEBUG_PRINTLN("  RESET = %d", P_LORA_RESET);
  MESH_DEBUG_PRINTLN("  BUSY  = %d", P_LORA_BUSY);

  
  MESH_DEBUG_PRINTLN("SX1262 pin state before begin:");
  MESH_DEBUG_PRINTLN("  PIN_USER_BTN  = %d", digitalRead(PIN_USER_BTN));
  MESH_DEBUG_PRINTLN("  NSS   = %d", digitalRead(P_LORA_NSS));
  MESH_DEBUG_PRINTLN("  RESET = %d", digitalRead(P_LORA_RESET));
  MESH_DEBUG_PRINTLN("  BUSY  = %d", digitalRead(P_LORA_BUSY));
  MESH_DEBUG_PRINTLN("  DIO1  = %d", digitalRead(P_LORA_DIO_1));
  
  #ifdef P_LORA_SCLK
  MESH_DEBUG_PRINTLN("  SCLK  = %d", P_LORA_SCLK);
  #else
  MESH_DEBUG_PRINTLN("  SCLK  = NOT DEFINED");
  #endif

  #ifdef P_LORA_MISO
  MESH_DEBUG_PRINTLN("  MISO  = %d", P_LORA_MISO);
  #else
  MESH_DEBUG_PRINTLN("  MISO  = NOT DEFINED");
  #endif

  #ifdef P_LORA_MOSI
  MESH_DEBUG_PRINTLN("  MOSI  = %d", P_LORA_MOSI);
  #else
  MESH_DEBUG_PRINTLN("  MOSI  = NOT DEFINED");
  #endif

  MESH_DEBUG_PRINTLN("  RXEN  = %d", SX126X_RXEN);
  MESH_DEBUG_PRINTLN("  TCXO  = %.1f", (float)SX126X_DIO3_TCXO_VOLTAGE);

  return radio.std_init(&SPI);
}

mesh::LocalIdentity radio_new_identity() {
  RadioNoiseListener rng(radio);
  return mesh::LocalIdentity(&rng); // create new random identity
}
