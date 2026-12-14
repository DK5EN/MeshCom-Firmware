# LoRa-Reichweite 433 MHz one-pager: Fable Verdict

> **ARCHIVED 2026-12-14.** Closed verdict of the review of `docs/lora-reichweite-433mhz-x50.html`. All
> findings F1 to F38 are resolved in `35391405` (wave 1) and `5e3ae4dd` (wave 2); the open points are
> listed under "Accepted limitations". The per-finding evidence files were session scratch and are not
> archived.

Target: `docs/lora-reichweite-433mhz-x50.html` at `77250ee3`. Seven finders (67 raw candidates), five
Opus verifiers. Nothing critical or high. At default inputs every headline number is correct; an
independent re-derivation and an independent P.526-15 implementation both match the page.

Regression test for the page: `tools/tests/test_lora_reichweite_page.mjs` (29 cases; every fixed
behaviour has a one-line mutation that turns its case red). The page selects the `mjs` gate step
(`tools/regression_select.py`).

## Wave status

| Wave | Content                                                   | Status                                                                                                                    |
| ---- | --------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------- |
| 1    | F1 to F18 (script and CSS behaviour) plus F38 (test)      | done, `35391405`. Advisor: one rework round (nine fixes had no failing test, four small page corrections), then APPROVED. |
| 2    | F19 to F37 (prose, sources, markup, accessibility markup) | done, `5e3ae4dd`. Advisor: one rework round (three wording must-fixes, ten small items, four test gaps), then APPROVED.   |

Host gate after each wave: PASS, 177 Unity envs, 5319 cases, 0 failed.

## Findings, wave 1 (behaviour)

| ID  | Severity   | Finding                                                                                                                                                              | Fix                                                                                             |
| --- | ---------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------- |
| F1  | low        | Line 219: ground-constant factor is 0.036, ITU-R P.526-15 eq. (11a) says 0.36. Rechenweg prints K ten times too small, lower limit −58,6 instead of −38,6 dB.        | `0.36`. Ranges at defaults move by less than 0,01 km.                                           |
| F2  | low-medium | Line 326: the LNA advantage is added as full dB in the N0+5 and N0+10 scenarios. At N0+10 with 3 dB the real gain is 0,22 dB; "Hört bis" shows 45,6 instead of 42,1. | Lower only the receiver's own noise figure, clamp at 0 dB.                                      |
| F3  | low        | Line 365: "Kontrolle in Zeile 15" points at kTB; the control is row 16.                                                                                              | `i+4`.                                                                                          |
| F4  | medium     | Line 369: "Kontrolle: NF aus Datenblatt" never reads the NF input. With NF 10 it still shows 6,0 dB, unflagged.                                                      | Relabel as datasheet reference, show the deviation of the input neutrally.                      |
| F5  | low-medium | Line 400: "Kontrolle L_FS + A = L_max" is true by construction and never compares.                                                                                   | Real comparison against L_max with 0,05 dB tolerance, text on mismatch.                         |
| F6  | medium     | Lines 408 to 413 and 262: the high-power Rechenweg block and the section 8 table show different km for the same node after one click (76,7 against 63,5 km).         | Name the state in the block header, note row when section 8 differs, LNA row, `rw()` on `#sel`. |
| F7  | low        | Rechenweg rows 24 and 37, half-metre heights, "Ring Δ": printed operands do not reproduce the printed result.                                                        | More operand decimals, one height formatter, Ring Δ from rounded values.                        |
| F8  | low        | `ex()` can print "NaN·10^…" and "10,00·10^…".                                                                                                                        | Guard zero, renormalise the mantissa.                                                           |
| F9  | medium     | `nv`: an out-of-range value (height 0,2 m, bandwidth 0, NF −1, empty) is replaced by the default while the field keeps the typed value.                              | Clamp to bounds, mark the field invalid and say which value was used. Frequency from 10 MHz.    |
| F10 | low-medium | Height unbounded: 1e8 m freezes the page for 33 s, 1e9 m throws and leaves sections 3, 6, 8 stale.                                                                   | Max 10 000 m, adaptive tick step.                                                               |
| F11 | medium     | Section 8 table prints "+-10 %" and an ASCII minus at TX 33 or 36 dBm.                                                                                               | One signed-percent formatter.                                                                   |
| F12 | low        | At TX 30 or 33 the reference row is indistinguishable from the PA row.                                                                                               | "(Ref.)" in the table row.                                                                      |
| F13 | medium     | Ring chart: labels overlap at capture 0 to 3 dB, leave the viewBox at victim SNR 0 dB, shrink to 8 px on phones, discs hide each other at TX 36.                     | Sort radii, scale to the largest, scaled font with halo, minimum label spacing.                 |
| F14 | low-medium | Zone bars overflow (123 %) at victim SNR 0 dB.                                                                                                                       | Scale to the largest of the three radii.                                                        |
| F15 | low        | Chart warning checks only the upper bounds.                                                                                                                          | Check both sides.                                                                               |
| F16 | low        | Header range assumes stable ≥ abort threshold; swapped thresholds give a wrong range.                                                                                | Min and max over all six distances.                                                             |
| F17 | medium     | Line 93: at 600 px and below all eight Rechenweg group headings vanish and the header shifts one column.                                                             | Delete the rule.                                                                                |
| F18 | medium     | Lines 418, 419: the Rechenweg toggle buttons lose keyboard focus on every press.                                                                                     | Refocus the rebuilt button.                                                                     |
| F38 | low        | No gate step reads the page; a change to its numbers is never checked.                                                                                               | `tools/tests/test_lora_reichweite_page.mjs`, selector entry, self-test case.                    |

## Findings, wave 2 (prose, sources, markup)

| ID  | Severity   | Finding                                                                                                                                                                | Fix                                                                          |
| --- | ---------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ---------------------------------------------------------------------------- |
| F19 | low        | Section 5 does not say that the beyond-horizon formula is only guaranteed to 2 dB from about 28 km (eq. 19); low masts fall below it.                                  | One sentence.                                                                |
| F20 | low        | NF from datasheet sensitivity excludes the RF-switch loss, on TX and RX.                                                                                               | One sentence in section 9, no invented dB figure.                            |
| F21 | low        | Sources: SNR limits are cited to AN1200.22, which has no such table (SX1261/2 datasheet Table 6-1 has). The 6 dB capture value and the Boosted Gain files are uncited. | Correct the list.                                                            |
| F22 | low        | Section 8 hard-codes "6 dB" next to the editable capture input and does not state full time overlap and equal bandwidth.                                               | Reword.                                                                      |
| F23 | low        | "Worst Case" is wrong: a victim at the abort threshold is worse (interference radius +2 km).                                                                           | Reword.                                                                      |
| F24 | low        | "Ring" is a lower bound; victims inside the hearing radius can also be hit.                                                                                            | One clause.                                                                  |
| F25 | low-medium | Prose for the LNA input must match F2.                                                                                                                                 | Replace the sentence.                                                        |
| F26 | low-medium | Section 9: "Heltec V3, 600–800 mW" misquotes the cited document (Heltec Stick V3; X510 about 600 mW; LPDA 9 dBi about 800 mW).                                         | Quote it correctly.                                                          |
| F27 | medium     | Boosted Gain is off on a stock node (`node_sset2` 0x0000). The default NF of 6 dB assumes it on; the page does not say so.                                             | Say it at the NF input and in section 9. Default stays 6 dB (see decisions). |
| F28 | low        | Header says "22 dBm" statically next to live results.                                                                                                                  | Live value.                                                                  |
| F29 | low        | One quantity, three names: Antennenhöhe, Mast, Masthöhe.                                                                                                               | One term.                                                                    |
| F30 | low        | "6371" beside "8.493"; "299 792 458" beside "433.175.000"; caption says "abgeschattet" although nothing is drawn; d_c lacks the 56 % remark.                           | Uniform separators, reword caption, one clause.                              |
| F31 | low        | Tables have no accessible name and no row headers.                                                                                                                     | `aria-label`, `th scope="row"`.                                              |
| F32 | low        | Results change without a status message; slider has no `aria-valuetext`.                                                                                               | One debounced `role="status"` line.                                          |
| F33 | low        | Charts: static `aria-label`, three without numbered caption.                                                                                                           | `aria-describedby`, "Abb. N" captions.                                       |
| F34 | low        | Series distinguished by hue only; legend swatches below 3:1.                                                                                                           | Direct labels, one dotted curve, swatch and segment borders.                 |
| F35 | low        | Print: page 2 three-quarters empty; pressed toggles and zone colours vanish without background printing.                                                               | One print rule.                                                              |
| F36 | low        | No `<main>`; bold text stands in for headings.                                                                                                                         | `<main>`, `<h3>`.                                                            |
| F37 | low        | House writing rules: eleven paragraphs over 300 characters, dashes as clause substitutes, bare ID "Q1", umlauts in SVG text.                                           | Split into bullets, reword, name the ID, `ae oe ue` in SVG text.             |

## Decisions

- **NF default stays 6 dB.** The page states the physical best case. F27 makes the assumption explicit
  and names the stock value. Flipping the default to 10 dB changes every headline number and is the
  operator's call.
- **Rechenweg keeps its own selectors (F6).** Coupling it to section 8 would cut the operand chain to the
  rows above.
- **Reference row keeps following the TX input (F12).** Defensible model choice; dropping rows would
  break the chart lookup.

## Corrections found by the advisor gates

- Wave 1: validation line printed an ASCII minus; signed deltas lacked the thousands separator; the LNA
  row's formula did not reproduce the printed noise floor; a negative capture printed "− −10,0".
- Wave 2: the 56 % remark on d_c was wrong for tall masts (earth bulge) and is now conditioned on a small
  bulge; the 28 km accuracy limit names the antenna height it holds for; "+22 dBm" is cited to Table 3-9;
  `src/meshcom_settings.h` is named as the source of the Boosted Gain default.

## Accepted limitations

- Ring chart: when radii are close, a label is pushed down for spacing and can sit in the band of another
  zone. Each label carries its own value and the table has the numbers.
- SVG labels read `hoert` / `stoert` (house rule: no umlauts inside SVG text). The rule's reason, box width,
  does not apply to these free centred labels; one line to change if real umlauts are preferred there.
- The validation message is CSS generated content on the input's label; it is part of the input's
  accessible name, not a separate live announcement.
- Sentences of the page's prose are not pinned by the test; the test covers numbers, markup contracts and
  script behaviour.

## Declined, with reason

- `<style>` elements inside `<body>` (html-validate): invalid, no user impact, moving eight blocks is
  churn in a self-contained artifact.
- `PW` re-assignment, hard-coded "1 W / 2 W", unused CSS custom properties: maintainability only.
- `dFS` cap: Fall A is meant to be huge.

## Refuted claims (do not re-investigate)

- Troposcatter onset "etwa 60 km" too early: refuted, P.452-17 eq. 45 crosses the diffraction loss at 53
  to 64 km; the finder used MHz where the formula wants GHz.
- SNR limits −17,5 / −20 dB not in the SX126x datasheet: refuted, SX1261/2 Rev. 1.2 Table 6-1 lists them.
- d_c "dasselbe Phänomen" overstated: refuted, F1 clearance c maps to a two-ray phase of π·c²; 60 % is
  1,13 rad, d_c is 1 rad (56 %).
- X50 wording too strong: refuted, the X-50N manual gives 430–440 MHz and 7.2 dB; a 1,7 m collinear tops
  out near 7,4 dBi.
- Capture criterion meaningless below the noise floor: refuted as a defect, the SX1276 datasheet
  specifies same-SF co-channel rejection of −6 dB at the noise floor; only the unstated assumptions hold
  (F22).
- "At most 4 font sizes": not applicable, the rule sits under "Slides".
- Dark mode, design tokens, TOC, footer, BLUF frame: not applicable, those sections of the writing skill
  cover Pages and Konzeptpapier.
- Chart grid lines as "dense background pattern": refuted, ordinary sparse chart grid.
- Reflow at 320 px, `overflow-x:clip`: refuted, nothing is clipped at a true 320 px viewport.
- Focus styling (WCAG 2.4.7): refuted, focus is visible on every control.
- Title vs. h1 vs. meta description: refuted.
- Radiohorizont legend dotted vs. drawn dashes, link-budget tile in dBm: refuted.
- HTML `min`/`max` attributes as the fix for F9: would mark the default height 10 as invalid in Chrome
  (`min=0.5`, `step=1`).
- Bisection returning a wrong root: refuted, L(d) is monotone on a 20 001-point grid over 6 frequencies,
  9 heights, 4 k-factors.
