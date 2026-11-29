"""Prototype MC5 encoders for the LORA-BYTES-01 experiments.

Modules:
  structure      binary envelope, callsign packing, path compression, POS / HEY / ACK fields
  run_structure  corpus driver for `structure` (CLI, JSON summary)

The experiments read third-party logs and keep only aggregate counters.
"""
