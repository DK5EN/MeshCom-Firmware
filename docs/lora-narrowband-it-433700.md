# Narrow LoRa for Italy: 15.6 kHz on 433.700 MHz

Status 2027-01-02: research and plan, nothing implemented. Target: ESP32 boards and the RAK4631. Code references are to
commit `89d7bf2f8`. Airtimes and sensitivities are calculated, not measured.

## Result

- LoRa with 15.6 kHz bandwidth is possible on the SX1262/SX1268 and the SX1276/SX1278.
- It fits the 20 kHz limit of the Italian band plan for 433.600 to 434.000 MHz. Our EU8 profile (433.175 MHz, 250 kHz) does not.
- The limit is national. No rule specific to northern Italy was found, so the profile should be called `IT`, not `NI`.
- Open before any release: frequency accuracy of the boards, the country code in the frame, and the legal question for home
  stations.

## Proposed profile

| Parameter        | Value                        | EU8 for comparison |
| ---------------- | ---------------------------- | ------------------ |
| Frequency        | 433.700 MHz                  | 433.175 MHz        |
| Bandwidth        | 15.6 kHz (exactly 15.625)    | 250 kHz            |
| Spreading factor | 7                            | 11                 |
| Coding rate      | 4/6                          | 4/6                |
| Preamble         | 8 symbols                    | 8 symbols          |
| Symbol time      | 8.2 ms                       | 8.2 ms             |
| Occupied range   | about 433.692 to 433.708 MHz | 433.050 to 433.300 |

Why these values:

- **15.6 kHz** is the widest LoRa step below 20 kHz; the next one is 20.8 kHz.
- **433.700 MHz** lies in the segment for all modes and among the digital channels (433.625 to 433.775 MHz). It stays about
  4.7 kHz below the lower edge of LoRa APRS (433.775 MHz with 125 kHz). The Italian plan also lists 433.700 MHz as the FAX
  activity frequency.
- **SF7** has the same symbol time as EU8, so a listen-before-talk check of a few symbols takes equally long.
- **SF6** would be as fast as EU8, but on the SX127x it works only without the explicit LoRa header that MeshCom needs.

| Frame     | EU8    | SF7 / 15.6 kHz |
| --------- | ------ | -------------- |
| 20 bytes  | 0.36 s | 0.51 s         |
| 60 bytes  | 0.71 s | 1.05 s         |
| 120 bytes | 1.25 s | 1.89 s         |
| 200 bytes | 1.98 s | 3.02 s         |
| 255 bytes | 2.48 s | 3.80 s         |

The calculated sensitivity is about 2 dB better than EU8. The channel carries about a third less traffic.

## Legal basis

| Source                                          | What it says                                                                                                                                                                        |
| ----------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| [Allegato 26][a26] to D.Lgs. 259/2003           | No limit in kHz. Art. 11: only bands the national frequency plan gives to amateurs. Art. 9(3): unattended repeaters must also follow the amateur band plan for each emission class. |
| [Ministry circular of 2022-05-16][circ]         | Names the IARU Region 1 band plan as the reference and prints an Italian version with bandwidth limits at -6 dB (page 6). In force since 2022-06-01.                                |
| [National frequency plan 2022 (PNRF)][pnrf]     | 430 to 434 MHz: amateur service secondary. 434 to 435 MHz: no amateur service. No bandwidth limit for amateurs in these rows.                                                       |
| [IARU Region 1 VHF Handbook 10.03 (2026)][iaru] | "No limit" for 433.000 to 434.5875 MHz. Note p: data modes such as LoRa with at most 125 kHz.                                                                                       |

Rows of the Italian band plan in the circular:

| Range (MHz)        | Maximum bandwidth | Modes              |
| ------------------ | ----------------- | ------------------ |
| 433.000 to 433.575 | 12 kHz            | FM / digital voice |
| 433.600 to 434.000 | 20 kHz            | all modes          |

What follows from this:

- The limit binds unattended stations that need their own authorisation, which includes gateways away from the operator's
  station. Whether it also binds a home station is open: art. 9(3) covers only repeaters, and the circular exempts automatic
  systems at the home station from the separate authorisation.
- The circular refers to the IARU plan "in force", and the current one is wider. This is an argument for 125 kHz, not a ruling.
- 433.300 MHz with 125 kHz, which is being discussed for Italy, lies in the 12 kHz segment and does not fit the printed plan
  either. The narrow MeshCore preset (62.5 kHz) is also too wide.
- It was not checked whether a newer circular or frequency plan exists. This is a reading of the texts, not legal advice.

## Risks

1. **Frequency accuracy (largest risk).** As a rule of thumb, LoRa tolerates an offset of a quarter of the bandwidth: 3.9 kHz,
   or 9 ppm at 433 MHz, between two nodes. With 250 kHz it is 62.5 kHz. Two boards with plain crystals of 10 ppm can miss each
   other. A temperature-compensated oscillator (TCXO) is probably required.
2. **Separate radio network.** `IT` and EU8 nodes do not hear each other. They meet only through gateways and the server.
3. **LoRa APRS.** Track mode sends on 433.775 MHz with 125 kHz, which breaks the same limit.
4. **Old firmware** resets an unknown bandwidth at start, so a node that goes back to an older version leaves the network.

Oscillators as far as the code shows them:

| Board                          | Oscillator                                                                                   |
| ------------------------------ | -------------------------------------------------------------------------------------------- |
| RAK4631                        | TCXO on DIO3 (`lora_rak4630_init()` in the SX126x-Arduino library)                           |
| T-ETH-Elite, PD4CW stick       | TCXO, 1.8 V                                                                                  |
| E220                           | started in TCXO mode, 1.6 V                                                                  |
| EoRa-S3-400TB                  | crystal or TCXO, detected at start                                                           |
| other ESP32 boards with SX126x | not visible: RadioLib starts them with its default TCXO voltage. Check the module data sheet |
| ESP32 boards with SX127x       | not visible in the code. Check the module data sheet                                         |

## Work in the firmware

### Both platforms

| Place                                                                           | Change                                                                                                                                                                                                                                                                                                                                                                                         |
| ------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Country code: `strCountry[]`, `max_country`, `src/lora_setchip.*`               | **Decision needed.** The code travels in the upper 4 bits of the modulation byte (`node_country << 4` in `aprs_functions.cpp`, `lora_functions.cpp`, `udp_frame.cpp`, `mc5_radio.cpp`). Codes 0 to 15 are taken. Code 16 would go out as 0 (EU). Options: reuse the retired code 0, or keep 16 locally and send an agreed value. Ask the MeshCom team, because server and apps read the field. |
| `kCountryRfProfiles[]`, `src/country_profile.cpp`                               | New row: 433.700 MHz, 15.6 kHz (nRF52: index 7), SF7, CR 4/6, preamble 8. If code 0 is reused, `countryCanonical()` must stop turning it into EU8.                                                                                                                                                                                                                                             |
| `sanitize` of `node_bw`, `src/settings_sanitize.cpp`                            | Accepts only 125/250/500 kHz (ESP32) and index 0 to 2 (nRF52). Without a change the bandwidth is discarded at every start.                                                                                                                                                                                                                                                                     |
| `cmdTxbw()`, `src/commands/cmd_radio.cpp`                                       | Accepts only 125 and 250 kHz. Needed for manual bench tests.                                                                                                                                                                                                                                                                                                                                   |
| Country 7 (manual) in `lora_setcountry()`                                       | Replaces every bandwidth other than 125/250 kHz by the default.                                                                                                                                                                                                                                                                                                                                |
| `getMOD()`, `src/lora_setchip.cpp`                                              | Reports 3 ("medium") for the new profile. Needs its own value, agreed like the country code.                                                                                                                                                                                                                                                                                                   |
| LoRa APRS: `lora_setchip_aprs()`, track mode                                    | Refuse it for `IT` with a clear message.                                                                                                                                                                                                                                                                                                                                                       |
| Fixed waiting times: `CSMA_*` in `configuration_global.h`, retries, ACK windows | Tuned to EU8 airtimes. Check them against frames that take 1.5 times as long. `TX_WATCHDOG_MS` (15 s) is long enough.                                                                                                                                                                                                                                                                          |
| Channel detection: `RADIOLIB_SX126X_DETPEAK` 25                                 | Chosen for SF11. The guide value in `mc5_seq.h` is SF + 13, so about 20 for SF7. Check both platforms.                                                                                                                                                                                                                                                                                         |
| MeshCom 5 copy: `mc5SfFor5()`                                                   | Returns 0 below SF8, so there is no MeshCom 5 profile for SF7. Keep it off.                                                                                                                                                                                                                                                                                                                    |
| Output with `%.0f kHz`                                                          | Prints 16 instead of 15.6.                                                                                                                                                                                                                                                                                                                                                                     |

### ESP32

- RadioLib takes `setBandwidth(15.6)` on both chip families. On the SX127x the value must be 15.6 within 0.001, so store 15.6,
  not 15.625.
- `lora_setchip_new()` passes the value through. Airtime comes from RadioLib.
- Boards with an external radio need the bridge to accept 15.6 kHz as well ([protocol](external-radio-protocol.md)). Not checked.

### RAK4631 (nRF52)

- The SX126x-Arduino library takes an index. Its table already holds 15.6 kHz as **index 7** (`Bandwidths[]` in `radio.cpp`).
- `radioBwStoredToKhz()`, `radioBwKhzToStored()` and `getBW()` know only index 0 to 2. Add 7.
- **Library bug to work around:** `RadioTimeOnAir()` reads `RadioLoRaSymbTime[Bandwidth - 4]`, a table for 125, 250 and 500 kHz.
  For 15.6 kHz the chip value is 1, so it reads in front of the table and returns garbage. Affected: channel use and
  `lora_time_on_air_ms()`. Use our own calculation. `mc5AirUs()` in `mc5_seq.h` takes any bandwidth, but is fixed to coding
  rate 4/5 and needs a parameter for 4/6.
- **Send timeout too short:** `TX_TIMEOUT_VALUE` is 3000 ms (`variants/wiscore_rak4631/configuration.h`). A frame of 200 bytes
  takes 3.02 s and one of 255 bytes 3.80 s, so the chip would abort long frames. Derive it from the airtime, for example
  airtime plus 500 ms as in `mc5TxTimeoutMs()`.
- The same conversions serve the T114 and the T-Echo. Their oscillators were not checked.

## Order of work

1. **Ask.** ARI or the ministry: does the 20 kHz limit bind home stations, and is the circular still current? MeshCom team:
   country code and modulation value.
2. **Bench proof first.** Small test build that allows `--txbw 15.6`, for one ESP32 with SX1262, one with SX127x and the RAK4631.
   At most 2 dBm, test traffic only to group `9999`. Needed: sanitizer, `cmdTxbw()`, index 7, airtime and send timeout on the RAK4631.
3. **Measure:**
   - frequency offset between every pair of boards, cold and warm
   - reception rate in both directions, with short and with 200-byte frames
   - bandwidth at -6 dB with a spectrum analyser or SDR, including the frequency error
4. **Decide.** Go on only if the boards hear each other reliably. Otherwise limit `IT` to boards with TCXO.
5. **Build the profile** with host tests: `test_radio_units`, `test_country_twin`, `test_settings_sanitize`, `test_csma_timing`, and
   an airtime test for 15.6 kHz.
6. **Small field test** in Italy, with licensed local operators and one gateway.

[a26]: https://www.mimit.gov.it/images/stories/documenti/allegati/Allegato_n_26_al_CdC_testo_vigente.pdf
[circ]: https://www.mimit.gov.it/images/stories/normativa/Circolare_16_05_2022_ripetitori_radioamatoriali.pdf
[pnrf]: https://www.certifico.com/component/attachments/download/31112
[iaru]: https://www.iaru-r1.org/wp-content/uploads/2026/02/VHF_Handbook_V10_03_final.pdf
