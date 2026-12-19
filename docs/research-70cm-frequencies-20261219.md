# 70 cm frequencies for the LoRa signal outside the ISM band

Research note, 2026-12-19. Status: information only, no code changed, nothing tried on air. Covers
Germany; Austria, Switzerland and other countries have their own rules and were not checked.

## Bottom line

- **By law** a 250 kHz signal may sit almost anywhere in 430-440 MHz.
- **By band plan** only 437.0-438.0 MHz is wide enough outside the ISM band (433.05-434.79 MHz), and
  that is inside the satellite segment.
- **Recommendation:** stay on 433.175 MHz with 250 kHz. To leave the ISM band, use 125 kHz and SF10
  on 434.900 or 439.700 MHz, after asking the DARC VHF/UHF/SHF section.
- **439.700 MHz needs a firmware change first:** `--txfreq` accepts 430-439 MHz only.

## Law (AFuV, Annex 1)

- The amateur service is primary in 430-440 MHz. Occupied bandwidth is limited to 2 MHz (7 MHz for
  amplitude-modulated television).
- The whole signal must stay inside the band. For 250 kHz the centre frequency is therefore
  430.125-439.875 MHz by calculation, with some margin in practice.
- Remote-controlled and automatic stations may only use the frequencies listed in their call sign
  assignment, with at most 50 W ERP above 30 MHz. Whether a private node counts as such a station is
  open; the Bundesnetzagentur would have to answer that.

## Band plan (DARC 05/2025, IARU Region 1)

| Range (MHz)     | Intended use                                                       | 250 kHz?                      |
| --------------- | ------------------------------------------------------------------ | ----------------------------- |
| 430.000-432.000 | repeater inputs, digital voice, packet                             | no                            |
| 432.000-433.000 | EME, CW, SSB, beacons, narrow modes                                | no                            |
| 434.800-435.000 | digital experiments, automatic stations, max. 200 kHz              | no, 125 kHz fits              |
| 435.000-437.000 | satellites; IARU also DATV/data from 436                           | not recommended               |
| 437.000-438.000 | satellites; DATV up to 1 MHz around 437.500 for automatic stations | width fits, with reservations |
| 438.000-439.600 | packet, digital voice, repeater outputs                            | no                            |
| 439.600-439.800 | digital experiments, automatic stations, max. 200 kHz              | no, 125 kHz fits              |
| 439.800-440.000 | digital voice, packet, paging                                      | no                            |

- 433.175 MHz is listed in the DARC plan as "Meshcom (250 kHz)".
- In 437.0-438.0 MHz the centre would have to be 437.125-437.875 MHz. The range is meant for DATV,
  not LoRa, and satellite downlinks there would suffer from a network that transmits all the time.
- The two 200 kHz ranges carry a footnote: wideband experiments "mit besonderen Auflagen" (special
  conditions), networked, automatic stations, 4.8 MHz shift. Those conditions need clarifying first.

## What 125 kHz would mean

|                                      | SF11 / 250 kHz (today) | SF10 / 125 kHz                                        |
| ------------------------------------ | ---------------------- | ----------------------------------------------------- |
| Raw bit rate before error correction | 1.34 kbit/s            | 1.22 kbit/s                                           |
| Sensitivity                          | reference              | about equal (3 dB less noise, 2.5 dB more SNR needed) |
| Hears today's 250 kHz network        | yes                    | no                                                    |

## State of the firmware

- `radioFreqInBand()` (`src/radio_units.cpp`) accepts 430-439 MHz less half the bandwidth. With
  125 kHz, `--txfreq` takes 434.900 but refuses 439.700.
- The country profiles in `src/country_profile.cpp` are a separate table. UK and UK8 already use
  125 kHz / SF10, on 439.9125 MHz.
- The profiles "VR2" (435.775), "435" (435.750) and "436" (436.250) use 250 kHz inside the satellite
  segment.

## Sources

- [AFuV, Annex 1](https://www.gesetze-im-internet.de/afuv_2005/anlage_1.html)
- [DARC band plan 70 cm, May 2025](https://www.darc.de/fileadmin/filemounts/referate/vus/bandplaene/UHF_Bandplan_70_cm_Mai_2025.pdf):
  the page for automatic stations is dated 05/2025, the general page still 08/2017
- [IARU Region 1 UHF band plan](https://www.iaru-r1.org/wp-content/uploads/2021/03/UHF-Bandplan.pdf):
  effective December 2020; IARU calls its 432 MHz part outdated
