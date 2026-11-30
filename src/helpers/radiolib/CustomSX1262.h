#pragma once

#include <RadioLib.h>
#include "MeshCore.h"

class CustomSX1262 : public SX1262 {
  uint32_t _preambleMillis = 66;
  uint32_t _maxPayloadMillis = 3934;
  uint32_t _activityAt = 0;
  bool _headerSeen = false;

  public:
    CustomSX1262(Module *mod) : SX1262(mod) { }

  #ifdef RP2040_PLATFORM
    bool std_init(SPIClassRP2040* spi = NULL)
  #else
    bool std_init(SPIClass* spi = NULL)
  #endif
    {
  #ifdef SX126X_DIO3_TCXO_VOLTAGE
      float tcxo = SX126X_DIO3_TCXO_VOLTAGE;
  #else
      float tcxo = 1.6f;
  #endif

  #ifdef LORA_CR
      uint8_t cr = LORA_CR;
  #else
      uint8_t cr = 5;
  #endif

  #ifdef SX126X_USE_REGULATOR_LDO
      constexpr bool useRegulatorLDO = SX126X_USE_REGULATOR_LDO;
  #else
      constexpr bool useRegulatorLDO = false;
  #endif

      MESH_DEBUG_PRINTLN("SX1262 regulator requested: %s", useRegulatorLDO ? "LDO" : "DC-DC");

  #if defined(P_LORA_SCLK)
    #ifdef NRF52_PLATFORM
      if (spi) {
        MESH_DEBUG_PRINTLN("SX1262: Setting SPI PINS");
        MESH_DEBUG_PRINTLN("MISO=%d SCK=%d MOSI=%d",
                        P_LORA_MISO,
                        P_LORA_SCLK,
                        P_LORA_MOSI);
        spi->setPins(P_LORA_MISO, P_LORA_SCLK, P_LORA_MOSI);
        MESH_DEBUG_PRINTLN("SX1262: Calling spi->begin");
        spi->begin();
        MESH_DEBUG_PRINTLN("SX1262: SPI Started");
        // TEMP: raw SPI diagnostic
        digitalWrite(P_LORA_NSS, HIGH);
        pinMode(P_LORA_NSS, OUTPUT);
        
        delay(10);
        
        MESH_DEBUG_PRINTLN("SX1262 raw SPI test:");
        
        spi->beginTransaction(SPISettings(2000000, MSBFIRST, SPI_MODE0));
        
        digitalWrite(P_LORA_NSS, LOW);
        
        uint8_t r0 = spi->transfer(0xC0);   // SX126x GetStatus
        uint8_t r1 = spi->transfer(0x00);
        
        digitalWrite(P_LORA_NSS, HIGH);
        
        spi->endTransaction();
        
        MESH_DEBUG_PRINTLN("  GetStatus RX[0] = 0x%02X", r0);
        MESH_DEBUG_PRINTLN("  GetStatus RX[1] = 0x%02X", r1);
        } else {
          MESH_DEBUG_PRINTLN("SX1262 ERROR: SPI Pointer is NULL");
        }
      
    #elif defined(RP2040_PLATFORM)
      if (spi) {
        spi->setMISO(P_LORA_MISO);
        //spi->setCS(P_LORA_NSS); // Setting CS results in freeze
        spi->setSCK(P_LORA_SCLK);
        spi->setMOSI(P_LORA_MOSI);
        spi->begin();
      }
    #else
      if (spi) spi->begin(P_LORA_SCLK, P_LORA_MISO, P_LORA_MOSI);
    #endif
  #endif
MESH_DEBUG_PRINTLN("SX1262 regulator requested: %s",
                   useRegulatorLDO ? "LDO" : "DC-DC");

// --- TEMP: SX1262 BUSY diagnostic ---
pinMode(P_LORA_BUSY, INPUT);

MESH_DEBUG_PRINTLN("SX1262 diagnostic: BUSY pin=%d", P_LORA_BUSY);
MESH_DEBUG_PRINTLN("SX1262 diagnostic: BUSY before begin=%d",
                   digitalRead(P_LORA_BUSY));

delay(10);

MESH_DEBUG_PRINTLN("SX1262 diagnostic: BUSY after 10ms=%d",
                   digitalRead(P_LORA_BUSY));
// --- END TEMP diagnostic ---

      MESH_DEBUG_PRINTLN("SX1262: calling RadioLib begin()");
      int status = begin(LORA_FREQ, LORA_BW, LORA_SF, cr, RADIOLIB_SX126X_SYNC_WORD_PRIVATE, LORA_TX_POWER, 16, tcxo, useRegulatorLDO);
      MESH_DEBUG_PRINTLN("SX1262: RadioLib begin returned %d", status);
      MESH_DEBUG_PRINTLN("SX1262 diagnostic: BUSY after begin=%d",
                   digitalRead(P_LORA_BUSY));
      //Temp debug commands to check state after radio.begin()
      MESH_DEBUG_PRINTLN("SX1262 pin state AFTER begin:");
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

      // if radio init fails with -707/-706, try again with tcxo voltage set to 0.0f
      if (status == RADIOLIB_ERR_SPI_CMD_FAILED || status == RADIOLIB_ERR_SPI_CMD_INVALID) {
        MESH_DEBUG_PRINTLN("SX1262 init failed with error %d, retrying with TCXO at 0.0V", status);
        tcxo = 0.0f;
        status = begin(LORA_FREQ, LORA_BW, LORA_SF, cr, RADIOLIB_SX126X_SYNC_WORD_PRIVATE, LORA_TX_POWER, 16, tcxo, useRegulatorLDO);
      }
      if (status != RADIOLIB_ERR_NONE) {
        Serial.print("ERROR: radio init failed: ");
        Serial.println(status);
        return false;  // fail
      }
    
      setCRC(1);
  
  #ifdef SX126X_CURRENT_LIMIT
      setCurrentLimit(SX126X_CURRENT_LIMIT);
  #endif
  #ifdef SX126X_DIO2_AS_RF_SWITCH
      setDio2AsRfSwitch(SX126X_DIO2_AS_RF_SWITCH);
  #endif
  #ifdef SX126X_RX_BOOSTED_GAIN
      setRxBoostedGainMode(SX126X_RX_BOOSTED_GAIN);
  #endif
  #if defined(SX126X_RXEN) || defined(SX126X_TXEN)
    #ifndef SX126X_RXEN
      #define SX126X_RXEN RADIOLIB_NC
    #endif
    #ifndef SX126X_TXEN
      #define SX126X_TXEN RADIOLIB_NC
    #endif
      setRfSwitchPins(SX126X_RXEN, SX126X_TXEN);
  #endif 

  // for improved RX with Heltec v4
  #ifdef SX126X_REGISTER_PATCH
    uint8_t r_data = 0;
    readRegister(0x8B5, &r_data, 1);
    r_data |= 0x01;
    writeRegister(0x8B5, &r_data, 1);
  #endif

      MESH_DEBUG_PRINTLN("SX1262 status=0x%02X device_errors=0x%04X", getStatus(), getDeviceErrors());

      return true;  // success
    }

    int16_t startReceive() override {
      // include the PREAMBLE_DETECTED irq bit in reported flags
      return SX1262::startReceive(RADIOLIB_SX126X_RX_TIMEOUT_INF, RADIOLIB_IRQ_RX_DEFAULT_FLAGS | (1UL << RADIOLIB_IRQ_PREAMBLE_DETECTED), RADIOLIB_IRQ_RX_DEFAULT_MASK, 0);
    }

    bool isReceiving() {
      uint32_t irq = getIrqFlags();
      bool preamble = irq & RADIOLIB_SX126X_IRQ_PREAMBLE_DETECTED; // bit 2
      bool header   = irq & RADIOLIB_SX126X_IRQ_HEADER_VALID;      // bit 4
      bool hdrErr   = irq & RADIOLIB_SX126X_IRQ_HEADER_ERR;        // bit 5
      uint32_t now  = millis();
      if (hdrErr) {
        clearIrqFlags(RADIOLIB_SX126X_IRQ_PREAMBLE_DETECTED | RADIOLIB_SX126X_IRQ_HEADER_VALID | RADIOLIB_SX126X_IRQ_HEADER_ERR | RADIOLIB_SX126X_IRQ_SYNC_WORD_VALID);
        _activityAt = 0;
        _headerSeen = false;
        return false;
      }
      if (!header && _headerSeen) {
        // something cleared the header flag, reset our state.
        _activityAt = 0; _headerSeen = false;
        return false;
      }

      if (header) {
        if (!_headerSeen) { _headerSeen = true; _activityAt = now; };
        if (now - _activityAt > _maxPayloadMillis) {
          MESH_DEBUG_PRINTLN("Clearing header IRQ after %ums", _maxPayloadMillis);
          clearIrqFlags(RADIOLIB_SX126X_IRQ_PREAMBLE_DETECTED | RADIOLIB_SX126X_IRQ_HEADER_VALID | RADIOLIB_SX126X_IRQ_HEADER_ERR | RADIOLIB_SX126X_IRQ_SYNC_WORD_VALID);
          _activityAt = 0; _headerSeen = false;
          return false;
        }
        return true;
      }
      if (preamble) {
        if (_activityAt == 0) _activityAt = now;
        if (now - _activityAt > _preambleMillis) {
          clearIrqFlags(RADIOLIB_SX126X_IRQ_PREAMBLE_DETECTED);
          _activityAt = 0;
          MESH_DEBUG_PRINTLN("Clearing preamble IRQ after %ums", _preambleMillis);

          return false;
        }
        return true;
      }
      _activityAt = 0; _headerSeen = false;
      return false;
    }

    void setPreambleMillis(uint32_t preambleMillis) {
      _preambleMillis = preambleMillis;
      MESH_DEBUG_PRINTLN("Set _preambleMillis=%u", _preambleMillis);
    }
    void setMaxPayloadMillis(uint32_t payloadMillis) {
      _maxPayloadMillis = payloadMillis;
      MESH_DEBUG_PRINTLN("Set _maxPayloadMillis=%u", _maxPayloadMillis);
    }

    bool getRxBoostedGainMode() {
      uint8_t rxGain = 0;
      readRegister(RADIOLIB_SX126X_REG_RX_GAIN, &rxGain, 1);
      return (rxGain == RADIOLIB_SX126X_RX_GAIN_BOOSTED);
    }
};
