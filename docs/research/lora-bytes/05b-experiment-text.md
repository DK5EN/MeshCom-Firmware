# LORA-BYTES-01 / 05b: experiment, short-text compression on the frame corpus

Wave 2, rank 3 of `04-research.md` section 11. Question: does a pre-trained static text model
shrink MeshCom chat payloads enough to justify carrying it in MC5? Corpus and parser as in
`02-corpus-stats.md`. Code: `tools/lora_corpus/encoders/text.py`, driver `run_text.py`, numbers in
`tools/lora_corpus/out/text_summary.json` (aggregates only). Trained tables stay outside the
repository (privacy rule); only their sizes are reported.

## 1. Verdict

- The kill criterion of 04 section 11 (under 25 percent average saving on TXT above 20 B) is
  **not met**: the best own model saves 46 to 52 percent on chat above 20 B on held-out data, and
  every own model with a word list or context model saves at least 35 percent. Unishox2 alone
  sits right on the line (26 to 27 percent).
- Best value per flash byte: order-2 context model with arithmetic coding. 22 kB of table gives
  44 to 50 percent above 20 B; 9 kB gives 42 to 46 percent; 47 kB gives 46 to 52 percent.
- Chat is about 11 percent of airtime, so even a 20 percent frame saving on chat is about 2
  percent of total airtime. The case for text compression is per-message latency and the long
  messages, not the channel load.
- Zero round trip failures in every method, split and domain (about 2200 to 2400 test messages
  per chat split).

## 2. Method

- Messages: distinct by (originator, msg_id, kind), bytes of the payload as logged. Chat 9427
  (21 undated), chat without the trailing `{NNN` ack request (`chat_core`) 9423, POS comment text
  28161, control text 12387. The models work on bytes, so Latin-1 and UTF-8 need no special case.
- Splits, both reported: by day (every 4th distinct day is test, undated messages excluded) and by
  sender (crc32 of the base call, one in four is test). Train and test are disjoint on the split
  key. Day split: 7188 train and 2218 test chat messages; sender split: 7009 and 2418.
- Leak check: 10.1 percent (day) and 3.1 percent (sender) of the test chat payloads are byte-equal
  to a training payload. The JSON repeats every figure on the novel-payload subset
  (`methods_novel_payloads_only`); it is up to 1.5 points lower, so the repeats do not carry the
  result.
- Own candidates: `huffman_bytes` (static Huffman, 257 symbols with end symbol), `wordN` (Huffman
  over bytes plus N dictionary words, the JSC idea with entropy-optimal code lengths),
  `cm_o2_Kctx` (order-2 byte model pruned to the K most frequent contexts, order-1 and order-0
  fallback with escape, 8 bit frequencies, 32 bit arithmetic coder). Tables are frozen; an end
  symbol terminates the message; trailing zero bytes are dropped (readers pad with zeros).
- Fallback: a one-bit flag in front of the stream (0 coded, 1 stored plus byte padding). It was
  executed and round-tripped for every own method: no message grows by more than one byte.
  Reported "saving" is `min(coded, raw)`, i.e. the flag is assumed to sit in the MC5 header; if
  it must live in the stream, the cost is one bit (the own coders already include it in the
  verified bound).
- Baselines: raw; Unishox2 (`unishox2-py3`); smaz (antirez C reference, built from the PyPI
  sdist and called through ctypes); zstd level 19 with a trained dictionary of 1, 4 and 16 kB,
  once with the default frame and once "minimal" (no magic, dict id, content size or checksum).
  shoco is not measured: no package or source could be obtained here.
- Saving = mean over messages of `1 - size/raw` (so short messages count as much as long ones);
  byte-weighted figures are in the JSON. Bits per char use code points (valid UTF-8) or bytes
  (Latin-1).

## 3. Chat, all methods (test split, mean saving percent with fallback)

| Method                       | Table (B) | Day all | Day >20 B | Sender all | Sender >20 B | Expands (day / sender) |
| ---------------------------- | --------: | ------: | --------: | ---------: | -----------: | ---------------------: |
| unishox2                     |         0 |    25.2 |      26.4 |       25.3 |         26.9 |            3.2% / 2.5% |
| smaz                         |         0 |    15.7 |      16.2 |       15.7 |         16.5 |          26.4% / 28.7% |
| zstd 16k dict, minimal frame |     16384 |    19.8 |      25.2 |       13.0 |         16.3 |          33.3% / 32.3% |
| zstd 16k dict, default frame |     16384 |    12.2 |      15.7 |        6.0 |          7.6 |          53.1% / 58.8% |
| huffman_bytes                |       129 |    25.6 |      28.1 |       26.7 |         29.0 |            1.8% / 1.1% |
| word256                      |      2130 |    35.9 |      38.3 |       32.9 |         35.3 |            1.4% / 2.3% |
| word1024                     |      8246 |    40.2 |      42.9 |       37.6 |         39.8 |            1.5% / 1.5% |
| word4096                     |     20128 |    42.4 |      44.9 |       39.2 |         41.4 |            2.0% / 2.5% |
| cm_o2_0ctx (order 1 and 0)   |      4243 |    38.4 |      41.7 |       36.1 |         39.2 |            1.8% / 2.2% |
| cm_o2_256ctx                 |      9392 |    42.1 |      45.8 |       38.4 |         41.7 |            2.2% / 2.9% |
| cm_o2_1024ctx                |     22897 |    46.1 |      50.1 |       41.0 |         44.1 |            2.0% / 3.2% |
| cm_o2_4096ctx                |     47501 |    48.3 |      52.2 |       43.0 |         46.0 |            1.7% / 3.0% |

"Expands" is the share of messages whose coded form is longer than the input before the
fallback (own methods; for the baselines it is the same quantity). zstd with a dictionary is
poor on 40 B inputs as expected, and its frame header alone costs 3 to 9 points. Table sizes of
the own models are bit-exact estimates of a flash image (9 bit symbols, 8 bit frequencies,
nibble code lengths); zstd tables are the dictionary only, the decoder is extra (tens of kB of
code).

Gain against table size (sender split, above 20 B, the stricter of the two): 0.13 kB 29.0,
2.2 kB 35.3 (word256), 4.2 kB 39.2 (cm, no order-2), 9.4 kB 41.7, 22 kB 44.1, 46 kB 46.0. The
curve flattens past about 20 kB; the day split is 4 to 6 points higher throughout because
conversations repeat within a day.

## 4. Per length bucket (chat, mean saving percent / expands percent, fallback applied to saving)

Day split, with bucket sizes 182, 318, 556, 721, 440 messages (one message above 150 B, ignored).

| Method        |      <=10 |    11-20 |    21-40 |    41-80 |   81-150 |
| ------------- | --------: | -------: | -------: | -------: | -------: |
| unishox2      |  15.6/9.9 | 24.2/4.7 | 26.6/1.4 | 26.9/1.1 | 25.2/4.8 |
| huffman_bytes |  7.6/17.0 | 22.6/0.6 | 27.2/0.7 | 28.6/0.3 | 28.6/0.2 |
| word4096      | 21.7/19.8 | 40.2/1.3 | 45.0/0.4 | 44.3/0.1 | 45.9/0.2 |
| cm_o2_1024ctx | 20.3/19.2 | 39.7/2.2 | 47.5/0.4 | 49.7/0.0 | 54.1/0.0 |
| cm_o2_4096ctx | 21.9/16.5 | 42.0/2.2 | 49.6/0.2 | 52.1/0.0 | 55.8/0.0 |

Sender split (197, 295, 592, 995, 339 messages).

| Method        |      <=10 |    11-20 |    21-40 |    41-80 |   81-150 |
| ------------- | --------: | -------: | -------: | -------: | -------: |
| unishox2      | 15.2/10.7 | 21.8/7.1 | 27.1/1.7 | 25.7/0.3 | 30.0/1.8 |
| word4096      | 19.0/24.4 | 38.3/3.7 | 41.9/0.3 | 41.3/0.0 | 41.1/0.0 |
| cm_o2_1024ctx | 16.3/29.4 | 37.2/4.8 | 43.6/1.0 | 44.0/0.0 | 45.0/0.0 |
| cm_o2_4096ctx | 18.5/27.9 | 40.1/3.4 | 45.4/1.4 | 46.3/0.0 | 46.2/0.0 |

Best method in every bucket and both splits is `cm_o2_4096ctx` (`cm_o2_1024ctx` within 2 to 3
points). Bits per character fall from about 6.1 (up to 10 B) to 3.7 (81 to 150 B, day split) for
the 4096-context model, against 8.2 raw and 5.9 to 6.3 for Unishox2. Up to 10 B nothing helps
much and a fifth to a third of the messages would expand without the fallback; those messages
are few bytes and the fallback makes the loss at most one byte.

## 5. Character classes (chat, mean saving percent, 4096-context model vs Unishox2)

| Class (day / sender share of test) | cm_o2_4096ctx |    word4096 | huffman_bytes |    unishox2 | smaz        |
| ---------------------------------- | ------------: | ----------: | ------------: | ----------: | ----------- |
| ASCII only (65% / 68%)             |   45.5 / 40.7 | 41.7 / 38.4 |   25.6 / 26.2 | 26.2 / 25.9 | 17.1 / 16.0 |
| UTF-8 with umlauts (15% / 14%)     |   49.0 / 47.9 | 41.6 / 39.2 |   28.2 / 27.6 | 26.9 / 25.0 | 15.9 / 14.4 |
| Latin-1, invalid UTF-8 (10% / 14%) |   53.5 / 48.6 | 46.2 / 44.4 |   29.2 / 29.7 | 22.6 / 24.6 | 15.1 / 17.8 |
| Emoji (9% / 4%)                    |   60.5 / 46.1 | 44.3 / 34.6 |   17.9 / 19.6 | 18.0 / 19.2 | 6.4 / 7.2   |

- The byte models treat Latin-1 umlauts, UTF-8 umlauts and emoji sequences as ordinary
  contexts, so no decoding or flag is needed and the 14 percent invalid-UTF-8 payloads gain as
  much as ASCII. Emoji bytes are repetitive, which the order-2 contexts exploit (small sample).
- Unishox2 takes text: the invalid-UTF-8 messages (230 and 346 test messages) only work through
  a Latin-1 detour that needs a flag in the frame to restore the original bytes. Without that
  flag they do not round trip. smaz and the plain Huffman cope but gain little.

## 6. POS comment text and control payloads

POS comment (free text before `#name` and `/X=`), own-domain models. Mean 9.5 B per comment, so
most are in the lowest buckets.

| Split  | Test msgs | Exact repeat of train | Best method (table)    | Saving | Unishox2 | Expands |
| ------ | --------: | --------------------: | ---------------------- | -----: | -------: | ------: |
| Day    |      7050 |                 99.5% | cm_o2_1024ctx (9.3 kB) |  78.7% |    15.7% |    0.3% |
| Sender |      6261 |                 16.8% | cm_o2_0ctx (2.1 kB)    |  34.4% |    16.6% |    8.3% |

The day split figure is memorisation: fixed stations beacon the same comment all day, so the
test comment is almost always in the training set. Use the sender split (about 33 percent
overall, but only 19 to 30 percent above 20 B and 8 to 24 percent of messages expand; larger
context tables overfit). Better handled by a station-profile reference than by a text model.

Control payloads (`{CET}` and the other control prefixes, 12387 messages): day split 75.5 percent
with the order-2 model (3.9 kB), 45 percent with plain Huffman, Unishox2 37 percent. The sender
split has only 25 test messages and says nothing. These are structured (timestamps), so a binary
field encoding beats any text model; the figure only shows the redundancy is there.

## 7. Airtime effect (chat, MeshCom profile SF11 BW250 CR4/6, preamble 8, symbol time 8.19 ms)

Symbol-rounded time on air of the frame with the raw payload against the frame with the
compressed payload, `cm_o2_4096ctx`, fallback applied. The "logged" row shrinks the logged MC4
frame; the "+H" rows assume a frame made of H bytes of overhead plus the payload (the
orchestrator combines this with the sibling's header result).

| Frame                | Day split ToA saving | Sender split ToA saving |
| -------------------- | -------------------: | ----------------------: |
| MC4 logged length    |                22.6% |                   18.9% |
| Payload only (H = 0) |                37.4% |                   31.7% |
| H = 10 B             |                32.9% |                   27.8% |
| H = 20 B             |                29.4% |                   24.9% |

Per message about 24 to 30 symbols (198 to 243 ms) saved; 91 to 92 percent of messages save at
least one symbol step. `cm_o2_1024ctx`: 21.7 and 18.1 percent on the MC4 frame; `word4096`: 19.2
and 17.0; Unishox2: 11.1 percent on both splits. Times 11 percent chat airtime this is about 2
percent of channel time.

## 8. Caveats

- One corpus, one language mix, collected from the logs of several nodes; the sender split is
  coarse (one in four base calls). The tables are trained and tested on the same population of
  conversations; a change in usage drifts them. A model id in the frame (04 section 6.3) is
  needed.
- Python evaluation of the model, not the C implementation. Size estimates are bit counts of the
  proposed layout, not a linked image; encoder and decoder code, RAM and CPU are not measured
  (wave 2 rule: only after the size result is promising; it is).
- Duplicate beacons count once per message id; repeated comments weigh heavily in POS.
- The decoder must run on every display node; arithmetic decoding of 50 bytes is a few thousand
  table lookups, trivial for ESP32 and nRF52 but unmeasured.
- Not measured: shoco, a trained smaz2, brotli, an LLM prior, word models with case folding or
  phrase entries, a combined word plus context model. The curve says more table gives
  diminishing returns past about 20 kB.
- Round trip failures: 0 in all runs. Unishox2 counted as round tripping only through the
  Latin-1 detour described in section 5.
