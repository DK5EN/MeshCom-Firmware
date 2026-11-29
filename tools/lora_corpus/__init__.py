"""Parser and statistics for captured MeshCom LoRa frames (campaign LORA-BYTES-01).

Modules:
  toa     LoRa time-on-air formula (SF11, BW250, CR4/6, preamble 8; 32 as sensitivity)
  parse   one console log line -> Frame
  corpus  walk log files and zips, deduplicate, stream Frames
  stats   aggregate counters and the JSON summary

The package reads third-party logs. It keeps only aggregate counters; no message text and no
call sign is written to any output.
"""
