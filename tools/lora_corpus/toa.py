"""LoRa time on air (Semtech SX127x/SX126x datasheet formula)."""

from __future__ import annotations

import math

# MeshCom on-air profile of the fleet: EU8 country profile, SF11 BW250 CR4/6, preamble 8
# (src/country_profile.cpp:90 "EU8 (preamble 8)"; field logs print "PREAMBLE: 8").
# Preamble 32 is only the fallback DEFAULT_PREAMPLE_LENGTH (src/configuration_global.h:259) for
# out-of-range country codes; the "255 B ~ 2.7 s" comment at configuration_global.h:461 is for
# preamble 32. Keep `preamble` a parameter: lora_toa_s(n, preamble=MC_PREAMBLE_FALLBACK).
MC_SF = 11
MC_BW_HZ = 250_000
MC_CR_DEN = 6  # coding rate 4/6
MC_PREAMBLE = 8
MC_PREAMBLE_FALLBACK = 32
MC_MAX_FRAME = 255


def lora_toa_s(
    payload_len: int,
    sf: int = MC_SF,
    bw_hz: int = MC_BW_HZ,
    cr_den: int = MC_CR_DEN,
    preamble: int = MC_PREAMBLE,
    explicit_header: bool = True,
    crc: bool = True,
    ldro: bool | None = None,
) -> float:
    """Time on air in seconds for a LoRa packet with `payload_len` payload bytes.

    `cr_den` is the coding-rate denominator 5..8 (4/5 .. 4/8). `ldro` None means automatic:
    low-data-rate optimisation is on when the symbol time is 16 ms or longer.
    """
    if not 5 <= cr_den <= 8:
        raise ValueError("cr_den must be 5..8")
    t_sym = (2**sf) / bw_hz
    de = (t_sym >= 0.016) if ldro is None else ldro
    ih = 0 if explicit_header else 1
    num = 8 * payload_len - 4 * sf + 28 + (16 if crc else 0) - 20 * ih
    den = 4 * (sf - (2 if de else 0))
    n_pay = 8 + max(math.ceil(num / den) * cr_den, 0)
    return (preamble + 4.25 + n_pay) * t_sym


def toa_table(max_len: int = 256, preamble: int = MC_PREAMBLE) -> tuple[float, ...]:
    """ToA in seconds for every payload length 0..max_len at the MeshCom profile."""
    return tuple(lora_toa_s(n, preamble=preamble) for n in range(max_len + 1))


TOA_S: tuple[float, ...] = toa_table(MC_MAX_FRAME)
TOA_S_P32: tuple[float, ...] = toa_table(MC_MAX_FRAME, MC_PREAMBLE_FALLBACK)


def toa_for(length: int, table: tuple[float, ...] = TOA_S) -> float:
    """ToA for a logged frame length; clamps to the 255 byte maximum."""
    if length < 0:
        return 0.0
    return table[min(length, MC_MAX_FRAME)]
