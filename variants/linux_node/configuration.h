/*
 * Linux headless board profile (prototype). It defines what a MeshCom variant must define so the firmware
 * compiles; no MeshCom file is changed. There is no radio chip, display, PMU, battery divider or Bluetooth:
 * the radio goes through EXTERNAL_RADIO, DISABLE_BATTERY / DISABLE_BLE are upstream's own opt-outs.
 * Pin numbers are the classic E22 profile's and name nothing real.
 */
#pragma once

#include <Arduino.h>
#include <configuration_global.h>

#define MODUL_HARDWARE 65 // DJ0CHE-SoftNode; a number, the pinned MeshCom does not know the name yet
#define RF_FREQUENCY 433.175000
#define LORA_APRS_FREQUENCY 433.775000
#define SX126X  // RadioLib SX1268 family

#define LORA_RST  27
#define LORA_DIO0 26 // BUSY
#define LORA_DIO1 33
#define LORA_CS   5
#define E22_RXEN  14
#define E22_TXEN  13
#define BOARD_LED 2

#define SX1268_CS   LORA_CS
#define SX1268_IRQ  LORA_DIO1
#define SX1268_RST  LORA_RST
#define SX1268_GPIO LORA_DIO0

#define LORA_PREAMBLE_LENGTH DEFAULT_PREAMPLE_LENGTH
#define LORA_CR 6
#define LORA_BANDWIDTH 250
#define LORA_SF 11
#define TX_POWER_MAX 20
#define TX_POWER_MIN 0
#define TX_OUTPUT_POWER 14
#define CURRENT_LIMIT 140
#define WAIT_TX 5

#define I2C_SDA 21
#define I2C_SCL 22

#define BUTTON_PIN 12

#define DISABLE_BATTERY
#define DISABLE_BLE

#ifndef LORA_SNR_STABLE_MIN_DB
#define LORA_SNR_STABLE_MIN_DB (-16)
#endif
