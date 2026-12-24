// Host-Test fuer src/byte_fifo.h -- der Byte-Ring, der die drei
// Schlitzringe (Telefon-Daten, Telefon-Kommandos, UDP-Ausgang) ersetzt.
//
//   pio test -e native_byte_fifo -f test_byte_fifo
//
// Die Faelle sind die, in denen ein Byte-Ring anders scheitern kann als ein
// Schlitzring: Umbruch eines Frames am Speicherende, Verdraengung ueber die
// Lesestelle hinweg (was addRingPointer() frueher stumm tat), der Verlauf
// nach dem Lesen, und die Generationszaehler, an denen der UDP-Drain
// erkennt, dass sein Frame waehrend des Sendens verdraengt wurde.

#include <unity.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <byte_fifo.h>

// BF_TEST_LOCK_HOOK (env:native_byte_fifo): byte_fifo.cpp ruft diese statt
// der nRF52-Sperre. depth muss nach jedem Aufruf wieder 0 sein.
static int lock_calls = 0;
static int lock_depth = 0;
void bf_test_lock(void) { lock_calls++; lock_depth++; }
void bf_test_unlock(void) { lock_depth--; }

static uint8_t store[64];
static byte_fifo_t f = BYTE_FIFO_INIT(store);

void setUp(void)
{
    lock_calls = 0;
    lock_depth = 0;
    memset(store, 0xEE, sizeof(store));
    bf_reset(&f);
    f.pushed = 0; // never reset by the API; the suite starts every case at seq 1
}

void tearDown(void) {}

static void fill(uint8_t *b, uint8_t len, uint8_t seed)
{
    for (int i = 0; i < len; i++)
        b[i] = (uint8_t)(seed + i);
}

static void expect_frame(uint8_t *got, uint8_t len, uint8_t seed, const char *what)
{
    uint8_t want[256];
    fill(want, len, seed);
    TEST_ASSERT_EQUAL_UINT8_ARRAY_MESSAGE(want, got, len, what);
}

// --- Grundlauf ---------------------------------------------------------------

static void test_empty_ring(void)
{
    uint8_t out[8];
    TEST_ASSERT_TRUE(bf_empty(&f));
    TEST_ASSERT_EQUAL_UINT8(0, bf_peek(&f, out, sizeof(out)));
    TEST_ASSERT_EQUAL_UINT16(0, bf_frames(&f));
    bf_pop(&f); // darf nichts tun
    TEST_ASSERT_EQUAL_UINT16(0, bf_unread(&f));
}

static void test_push_peek_pop_in_order(void)
{
    uint8_t a[10], b[7], out[32];
    fill(a, 10, 0x10);
    fill(b, 7, 0x40);
    TEST_ASSERT_EQUAL_INT(0, bf_push(&f, a, 10));
    TEST_ASSERT_EQUAL_INT(0, bf_push(&f, b, 7));
    TEST_ASSERT_EQUAL_UINT16(2, bf_unread(&f));
    TEST_ASSERT_EQUAL_UINT16(19, bf_used(&f));

    TEST_ASSERT_EQUAL_UINT8(10, bf_peek(&f, out, sizeof(out)));
    expect_frame(out, 10, 0x10, "first frame");
    bf_pop(&f);
    TEST_ASSERT_EQUAL_UINT8(7, bf_peek(&f, out, sizeof(out)));
    expect_frame(out, 7, 0x40, "second frame");
    bf_pop(&f);
    TEST_ASSERT_TRUE(bf_empty(&f));
    // Verlauf bleibt liegen
    TEST_ASSERT_EQUAL_UINT16(2, bf_frames(&f));
}

static void test_push2_concatenates_two_parts(void)
{
    // Der Telefon-Ring haengt an jeden Frame 4 Byte Zeitstempel an.
    uint8_t a[5] = {1, 2, 3, 4, 5}, t[4] = {0xAA, 0xBB, 0xCC, 0xDD}, out[16];
    TEST_ASSERT_EQUAL_INT(0, bf_push2(&f, a, 5, t, 4));
    TEST_ASSERT_EQUAL_UINT8(9, bf_peek(&f, out, sizeof(out)));
    uint8_t want[9] = {1, 2, 3, 4, 5, 0xAA, 0xBB, 0xCC, 0xDD};
    TEST_ASSERT_EQUAL_UINT8_ARRAY(want, out, 9);
}

static void test_peek_truncates_but_reports_full_length(void)
{
    uint8_t a[20], out[8];
    fill(a, 20, 0x30);
    bf_push(&f, a, 20);
    memset(out, 0, sizeof(out));
    TEST_ASSERT_EQUAL_UINT8(20, bf_peek(&f, out, 8));
    expect_frame(out, 8, 0x30, "first 8 bytes");
}

static void test_rejects_zero_and_oversize(void)
{
    uint8_t a[64];
    TEST_ASSERT_EQUAL_INT(-1, bf_push(&f, a, 0));
    TEST_ASSERT_EQUAL_INT(-1, bf_push(&f, a, 64)); // 64+1 > cap 64
    TEST_ASSERT_EQUAL_INT(0, bf_push(&f, a, 63));  // 63+1 == cap: passt genau
    TEST_ASSERT_EQUAL_UINT16(64, bf_used(&f));
    TEST_ASSERT_EQUAL_INT(-1, bf_push2(&f, a, 200, a, 100)); // 300 > 255
}

// --- Umbruch -----------------------------------------------------------------

static void test_frame_wraps_around_the_end(void)
{
    // 3 x 20 Byte = 63 belegt. Das vierte muss das erste verdraengen und
    // bricht dabei bei Byte 63 um.
    uint8_t a[20], out[32];
    for (int i = 0; i < 3; i++)
    {
        fill(a, 20, (uint8_t)(i * 0x20));
        TEST_ASSERT_EQUAL_INT(0, bf_push(&f, a, 20));
    }
    bf_pop(&f); // erstes gelesen -> Verdraengung kostet keinen ungelesenen
    fill(a, 20, 0x60);
    TEST_ASSERT_EQUAL_INT(0, bf_push(&f, a, 20));
    TEST_ASSERT_EQUAL_UINT16(3, bf_frames(&f));
    TEST_ASSERT_EQUAL_UINT16(3, bf_unread(&f));

    TEST_ASSERT_EQUAL_UINT8(20, bf_peek(&f, out, sizeof(out)));
    expect_frame(out, 20, 0x20, "second survives");
    bf_pop(&f);
    bf_pop(&f);
    TEST_ASSERT_EQUAL_UINT8(20, bf_peek(&f, out, sizeof(out)));
    expect_frame(out, 20, 0x60, "wrapped frame intact");
}

static void test_many_wraps_keep_order(void)
{
    // Lange Folge mit wechselnden Laengen; jeder Frame muss so zurueckkommen,
    // wie er hineinging, in Reihenfolge, ueber viele Umbrueche.
    uint8_t a[40], out[40];
    uint8_t next_in = 0, next_out = 0;
    for (int round = 0; round < 500; round++)
    {
        uint8_t len = (uint8_t)(1 + (round * 7) % 30);
        fill(a, len, next_in);
        int lost = bf_push(&f, a, len);
        TEST_ASSERT_TRUE_MESSAGE(lost >= 0, "push rejected");
        next_out = (uint8_t)(next_out + lost); // verdraengte ungelesene ueberspringen
        next_in++;
        if (round % 3 == 0)
        {
            uint8_t l = bf_peek(&f, out, sizeof(out));
            TEST_ASSERT_NOT_EQUAL(0, l);
            char msg[48];
            snprintf(msg, sizeof(msg), "round %d frame %u", round, next_out);
            expect_frame(out, l, next_out, msg);
            bf_pop(&f);
            next_out++;
        }
    }
}

// --- Verdraengung ------------------------------------------------------------

static void test_eviction_moves_tail_and_counts_unread(void)
{
    uint8_t a[30], out[32];
    fill(a, 30, 0x00);
    bf_push(&f, a, 30);           // 31 belegt
    fill(a, 30, 0x40);
    bf_push(&f, a, 30);           // 62 belegt, beide ungelesen
    fill(a, 10, 0x80);
    int lost = bf_push(&f, a, 10); // braucht 11, frei sind 2 -> erster fliegt
    TEST_ASSERT_EQUAL_INT(1, lost);
    TEST_ASSERT_EQUAL_UINT16(2, bf_unread(&f));
    TEST_ASSERT_EQUAL_UINT8(30, bf_peek(&f, out, sizeof(out)));
    expect_frame(out, 30, 0x40, "tail moved to the survivor");
}

static void test_eviction_of_read_history_is_free(void)
{
    uint8_t a[30];
    fill(a, 30, 0x00);
    bf_push(&f, a, 30);
    bf_push(&f, a, 30);
    bf_pop(&f);
    bf_pop(&f);
    TEST_ASSERT_EQUAL_UINT16(2, bf_frames(&f));
    int lost = bf_push(&f, a, 30); // verdraengt einen GELESENEN Frame
    TEST_ASSERT_EQUAL_INT(0, lost);
    TEST_ASSERT_EQUAL_UINT16(1, bf_unread(&f));
    TEST_ASSERT_EQUAL_UINT16(2, bf_frames(&f));
}

static void test_tail_gen_detects_eviction_during_send(void)
{
    // Das Muster des UDP-Drains: peek, etwas Langsames tun, dann nur pop(),
    // wenn niemand den Frame inzwischen verdraengt hat.
    uint8_t a[30], out[32];
    fill(a, 30, 0x00);
    bf_push(&f, a, 30);
    uint16_t g = bf_tail_gen(&f);
    bf_peek(&f, out, sizeof(out));
    // Schreiber ueberholt: zwei weitere 30er verdraengen den ersten.
    bf_push(&f, a, 30);
    bf_push(&f, a, 30);
    TEST_ASSERT_NOT_EQUAL(g, bf_tail_gen(&f));
    // Ohne Verdraengung bleibt die Generation stehen.
    bf_reset(&f);
    bf_push(&f, a, 30);
    g = bf_tail_gen(&f);
    bf_peek(&f, out, sizeof(out));
    bf_push(&f, a, 20);
    TEST_ASSERT_EQUAL_UINT16(g, bf_tail_gen(&f));
    bf_pop(&f);
    TEST_ASSERT_NOT_EQUAL(g, bf_tail_gen(&f));
}

// BLE-N1 (Advisor 2026-09-29): der BLE-Drain las bf_peek() und danach
// bf_tail_gen(). Verdraengt ein Schreiber (nRF52: OnRxDone im LORA-Task) den
// Frame A genau dazwischen, haelt der Leser A mit der Generation von B -- und
// pop()t B, der nie gesendet wurde. Hier die Verschraenkung von Hand.
static void push_a_b_then_evict_a(uint8_t *out, uint16_t outmax, bool atomic,
                                  uint16_t *gen)
{
    uint8_t a[20], b[20], c[30];
    fill(a, 20, 0x10);
    fill(b, 20, 0x40);
    fill(c, 30, 0x70);
    bf_push(&f, a, 20);   // 21 Byte
    bf_push(&f, b, 20);   // 42 Byte
    if (atomic)
        bf_peek_gen(&f, out, outmax, gen);
    else
        bf_peek(&f, out, outmax);
    // Schreiber: 31 Byte passen nur, wenn A (21) weicht -> Ende bei B.
    TEST_ASSERT_EQUAL_INT(1, bf_push(&f, c, 30));
    if (!atomic)
        *gen = bf_tail_gen(&f);   // alte Reihenfolge: Generation NACH dem Peek
}

static void test_old_peek_then_gen_pops_unsent_frame(void)
{
    uint8_t out[32];
    uint16_t gen = 0;
    push_a_b_then_evict_a(out, sizeof(out), false, &gen);
    expect_frame(out, 20, 0x10, "leser haelt A");
    // Die alte Pruefung "gleiche Generation?" sagt ja -- und nimmt B.
    TEST_ASSERT_EQUAL_UINT16(gen, bf_tail_gen(&f));
    bf_pop(&f);
    uint8_t next[32];
    TEST_ASSERT_EQUAL_UINT8(30, bf_peek(&f, next, sizeof(next)));   // B ist weg, ungesendet
}

static void test_peek_gen_and_pop_if_keep_unsent_frame(void)
{
    uint8_t out[32];
    uint16_t gen = 0;
    push_a_b_then_evict_a(out, sizeof(out), true, &gen);
    expect_frame(out, 20, 0x10, "leser haelt A");
    // A ist verdraengt: pop_if nimmt nichts, B bleibt als naechster Frame.
    TEST_ASSERT_FALSE(bf_pop_if(&f, gen));
    uint8_t next[32];
    TEST_ASSERT_EQUAL_UINT8(20, bf_peek(&f, next, sizeof(next)));
    expect_frame(next, 20, 0x40, "B bleibt");
    // Ohne Verdraengung nimmt pop_if genau den gelesenen Frame.
    uint16_t g2 = 0;
    bf_peek_gen(&f, next, sizeof(next), &g2);
    TEST_ASSERT_TRUE(bf_pop_if(&f, g2));
    TEST_ASSERT_EQUAL_UINT8(30, bf_peek(&f, next, sizeof(next)));
}

static void test_peek_gen_and_pop_if_take_the_lock(void)
{
    uint8_t a[5], out[8];
    uint16_t gen = 0;
    fill(a, 5, 0x20);
    bf_push(&f, a, 5);
    lock_calls = 0;
    bf_peek_gen(&f, out, sizeof(out), &gen);
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, lock_calls, "bf_peek_gen takes the ring lock once");
    bf_pop_if(&f, gen);
    TEST_ASSERT_EQUAL_INT_MESSAGE(2, lock_calls, "bf_pop_if takes the ring lock once");
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, lock_depth, "and releases it");
}

// --- Verlauf -----------------------------------------------------------------

static void test_history_iterates_oldest_to_newest_including_read(void)
{
    uint8_t a[8], out[16];
    for (int i = 0; i < 4; i++)
    {
        fill(a, 8, (uint8_t)(i * 0x10));
        bf_push(&f, a, 8);
    }
    bf_pop(&f);
    bf_pop(&f); // zwei gelesen, zwei ungelesen -- der Verlauf hat alle vier
    bf_iter_t it;
    bf_iter_begin(&f, &it);
    for (int i = 0; i < 4; i++)
    {
        TEST_ASSERT_EQUAL_UINT8(8, bf_iter_next(&f, &it, out, sizeof(out)));
        char msg[32];
        snprintf(msg, sizeof(msg), "history %d", i);
        expect_frame(out, 8, (uint8_t)(i * 0x10), msg);
    }
    TEST_ASSERT_EQUAL_UINT8(0, bf_iter_next(&f, &it, out, sizeof(out)));
}

static void test_history_stops_after_eviction_mid_walk(void)
{
    uint8_t a[30], out[32];
    fill(a, 30, 0x00);
    bf_push(&f, a, 30);
    bf_push(&f, a, 30);
    bf_iter_t it;
    bf_iter_begin(&f, &it);
    TEST_ASSERT_EQUAL_UINT8(30, bf_iter_next(&f, &it, out, sizeof(out)));
    bf_push(&f, a, 30); // verdraengt den ersten, verschiebt oldest
    TEST_ASSERT_EQUAL_UINT8(0, bf_iter_next(&f, &it, out, sizeof(out)));
}

static void test_reset_clears_everything(void)
{
    uint8_t a[8];
    bf_push(&f, a, 8);
    bf_push(&f, a, 8);
    bf_reset(&f);
    TEST_ASSERT_TRUE(bf_empty(&f));
    TEST_ASSERT_EQUAL_UINT16(0, bf_frames(&f));
    TEST_ASSERT_EQUAL_UINT16(0, bf_used(&f));
}


// bf_unread()/bf_frames() zaehlen FRAMES, bf_used() zaehlt BYTES. Der
// Unterschied hat einmal Geld gekostet: eine Drossel verglich bf_unread()
// direkt mit der Ringkapazitaet in Byte, war damit still wirkungslos und
// liess sendMheard() die gerade selbst geschriebenen Frames verdraengen.
// Dieser Fall nagelt die Einheiten fest, damit der naechste Leser sie nicht
// wieder verwechselt.
static void test_unread_counts_frames_used_counts_bytes(void)
{
    uint8_t a[20];
    memset(a, 'x', sizeof(a));

    bf_push(&f, a, (uint8_t)sizeof(a));

    // EIN Frame -- nicht 20, nicht 21.
    TEST_ASSERT_EQUAL_UINT16(1, bf_unread(&f));
    TEST_ASSERT_EQUAL_UINT16(1, bf_frames(&f));
    // Bytes dagegen: Nutzlast plus Laengenbyte.
    TEST_ASSERT_EQUAL_UINT16(21, bf_used(&f));

    bf_push(&f, a, (uint8_t)sizeof(a));
    TEST_ASSERT_EQUAL_UINT16(2, bf_unread(&f));
    TEST_ASSERT_EQUAL_UINT16(42, bf_used(&f));

    // bf_pop() senkt nur die ungelesenen Frames; der Verlauf und damit
    // bf_used() bleibt stehen. Wer bf_used() als Drossel nimmt, haengt nach
    // dem ersten vollen Ringumlauf dauerhaft.
    bf_pop(&f);
    TEST_ASSERT_EQUAL_UINT16(1, bf_unread(&f));
    TEST_ASSERT_EQUAL_UINT16(2, bf_frames(&f));
    TEST_ASSERT_EQUAL_UINT16(42, bf_used(&f));
}

// --- Regressionen aus #1157 (f1c5b14f) --------------------------------------

// bf_iter_begin() las oldest/frames/evict_gen ungesperrt; eine Verdraengung
// dazwischen liess die Web-Nachrichtenseite Muell rendern.
static void test_iter_begin_reads_under_lock(void)
{
    uint8_t a[5];
    fill(a, 5, 0x20);
    bf_push(&f, a, 5);
    lock_calls = 0;

    bf_iter_t it;
    bf_iter_begin(&f, &it);

    TEST_ASSERT_EQUAL_INT_MESSAGE(1, lock_calls, "bf_iter_begin takes the ring lock");
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, lock_depth, "and releases it");
}

// Der BLE-Config-Burst (bis 12 Frames zu 245 Byte) geht auf einmal in den
// Kommando-Ring. 3072 Byte halten ihn ohne Verlust; 2048 (vorher Klassik,
// S3, RAK) verlieren Frames -- die ersten, also das I-Register.
static int push_burst(byte_fifo_t *r)
{
    uint8_t b[245];
    int lost = 0;
    for (int i = 0; i < 12; i++)
    {
        fill(b, sizeof(b), (uint8_t)(i * 7));
        lost += bf_push(r, b, sizeof(b));
    }
    return lost;
}

static void test_config_burst_fits_3072_not_2048(void)
{
    static uint8_t big[3072];
    static uint8_t old[2048];
    byte_fifo_t rb = BYTE_FIFO_INIT(big);
    byte_fifo_t ro = BYTE_FIFO_INIT(old);

    TEST_ASSERT_EQUAL_INT(0, push_burst(&rb));
    TEST_ASSERT_EQUAL_UINT16(12, bf_unread(&rb));
    uint8_t out[256];
    TEST_ASSERT_EQUAL_UINT8(245, bf_peek(&rb, out, sizeof(out)));
    expect_frame(out, 245, 0, "first burst frame survives");

    TEST_ASSERT_TRUE_MESSAGE(push_burst(&ro) > 0, "2048 B cannot hold the worst-case burst");
}

// --- Speicher loesen / anbinden (BLE-Pause, AU-17) ---------------------------

static void test_detached_ring_is_empty_and_drops(void)
{
    uint8_t a[10], out[16];
    fill(a, 10, 1);
    TEST_ASSERT_EQUAL_INT(0, bf_push(&f, a, 10));
    TEST_ASSERT_EQUAL_INT(0, bf_push(&f, a, 10));
    bf_pop(&f);

    uint8_t *old = bf_detach(&f);
    TEST_ASSERT_TRUE(old == store);
    TEST_ASSERT_FALSE(bf_has_storage(&f));
    TEST_ASSERT_TRUE(bf_empty(&f));
    TEST_ASSERT_EQUAL_UINT16(0, bf_frames(&f));
    TEST_ASSERT_EQUAL_UINT16(0, bf_used(&f));

    // drop, never a write: the old storage must stay untouched
    memset(store, 0xEE, sizeof(store));
    TEST_ASSERT_EQUAL_INT(-1, bf_push(&f, a, 10));
    TEST_ASSERT_EQUAL_INT(-1, bf_push2(&f, a, 5, a, 5));
    for (size_t i = 0; i < sizeof(store); i++)
        TEST_ASSERT_EQUAL_UINT8(0xEE, store[i]);
    TEST_ASSERT_EQUAL_UINT8(0, bf_peek(&f, out, sizeof(out)));
    uint16_t gen = 0;
    TEST_ASSERT_EQUAL_UINT8(0, bf_peek_gen(&f, out, sizeof(out), &gen));
    bf_pop(&f); // darf nichts tun
    TEST_ASSERT_EQUAL_UINT16(0, bf_unread(&f));
    bf_iter_t it;
    bf_iter_begin(&f, &it);
    TEST_ASSERT_EQUAL_UINT8(0, bf_iter_next(&f, &it, out, sizeof(out)));
    TEST_ASSERT_TRUE_MESSAGE(f.buf == NULL, "detached ring holds no pointer (freed memory is never reachable)");
    // the frame queued before the detach must be gone after the re-attach
    bf_attach(&f, store, sizeof(store)); // restore for the other tests
    TEST_ASSERT_TRUE_MESSAGE(bf_empty(&f), "no frame survives detach + attach");
    TEST_ASSERT_EQUAL_UINT8(0, bf_peek(&f, out, sizeof(out)));
    TEST_ASSERT_EQUAL_UINT16(0, bf_frames(&f));
    TEST_ASSERT_EQUAL_UINT16(0, bf_used(&f));
    bf_iter_begin(&f, &it);
    TEST_ASSERT_EQUAL_UINT8(0, bf_iter_next(&f, &it, out, sizeof(out)));
}

static void test_reattach_works_again(void)
{
    uint8_t a[10], out[16];
    fill(a, 10, 7);
    bf_detach(&f);
    TEST_ASSERT_EQUAL_INT(-1, bf_push(&f, a, 10));

    uint8_t other[32];
    bf_attach(&f, other, sizeof(other));
    TEST_ASSERT_TRUE(bf_has_storage(&f));
    TEST_ASSERT_EQUAL_UINT16(32, f.cap);
    TEST_ASSERT_TRUE(bf_empty(&f));
    TEST_ASSERT_EQUAL_INT(0, bf_push(&f, a, 10));
    TEST_ASSERT_EQUAL_UINT8(10, bf_peek(&f, out, sizeof(out)));
    expect_frame(out, 10, 7, "frame after re-attach");
    bf_pop(&f);
    TEST_ASSERT_TRUE(bf_empty(&f));
    bf_attach(&f, store, sizeof(store)); // restore for the other tests
}

// --- Detach / attach under the ring lock (AU job task vs loop task race) ------

// The AU job task detaches while producers on the loop task push. Every ring access must be
// inside the lock: a rejected push (cap checked against a detached ring) included.
static void test_detach_and_attach_take_the_lock(void)
{
    lock_calls = 0;
    uint8_t *old = bf_detach(&f);
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, lock_calls, "bf_detach takes the ring lock once");
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, lock_depth, "and releases it");
    TEST_ASSERT_TRUE(old == store);

    lock_calls = 0;
    bf_attach(&f, store, sizeof(store));
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, lock_calls, "bf_attach takes the ring lock once");
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, lock_depth, "and releases it");
}

static void test_push_cap_check_is_under_lock(void)
{
    uint8_t a[10];
    fill(a, 10, 3);
    lock_calls = 0;
    TEST_ASSERT_EQUAL_INT(0, bf_push(&f, a, 10));
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, lock_calls, "accepted push: one lock");
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, lock_depth, "released");

    bf_detach(&f);
    lock_calls = 0;
    TEST_ASSERT_EQUAL_INT(-1, bf_push(&f, a, 10));
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, lock_calls, "push on a detached ring checks cap under the lock");
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, lock_depth, "and releases it on the reject path");

    // oversize / empty are rejected without touching the ring: no lock needed
    bf_attach(&f, store, sizeof(store));
    lock_calls = 0;
    TEST_ASSERT_EQUAL_INT(-1, bf_push2(&f, a, 0, NULL, 0));
    TEST_ASSERT_EQUAL_INT(0, lock_depth);
}

static void test_detach_is_idempotent(void)
{
    uint8_t a[10];
    fill(a, 10, 9);
    bf_push(&f, a, 10);
    uint8_t *first = bf_detach(&f);
    TEST_ASSERT_TRUE(first == store);
    uint8_t *second = bf_detach(&f);
    TEST_ASSERT_TRUE_MESSAGE(second == NULL, "second detach returns NULL: no double free");
    TEST_ASSERT_FALSE(bf_has_storage(&f));
    TEST_ASSERT_TRUE(bf_empty(&f));
    TEST_ASSERT_EQUAL_INT(-1, bf_push(&f, a, 10));
    bf_attach(&f, store, sizeof(store));
}

static void test_attach_twice_resets_and_keeps_last_storage(void)
{
    uint8_t a[10], out[16];
    fill(a, 10, 5);
    uint8_t other[32];
    bf_detach(&f);
    bf_attach(&f, other, sizeof(other));
    bf_push(&f, a, 10);
    bf_attach(&f, store, sizeof(store)); // second attach: empty again, new storage wins
    TEST_ASSERT_TRUE(f.buf == store);
    TEST_ASSERT_EQUAL_UINT16(sizeof(store), f.cap);
    TEST_ASSERT_TRUE_MESSAGE(bf_empty(&f), "queued frame dropped by the second attach");
    TEST_ASSERT_EQUAL_UINT8(0, bf_peek(&f, out, sizeof(out)));
    TEST_ASSERT_EQUAL_INT(0, bf_push(&f, a, 10));
    TEST_ASSERT_EQUAL_UINT8(10, bf_peek(&f, out, sizeof(out)));
    expect_frame(out, 10, 5, "ring works on the second storage");
}

static void test_readers_and_stale_gen_on_detached_ring(void)
{
    uint8_t a[10], out[16];
    fill(a, 10, 1);
    bf_push(&f, a, 10);
    bf_iter_t it;
    bf_iter_begin(&f, &it); // iterator taken BEFORE the detach
    uint16_t gen = 0;
    bf_peek_gen(&f, out, sizeof(out), &gen);

    bf_detach(&f);
    TEST_ASSERT_EQUAL_UINT8_MESSAGE(0, bf_iter_next(&f, &it, out, sizeof(out)), "stale iterator ends");
    TEST_ASSERT_FALSE_MESSAGE(bf_pop_if(&f, gen), "stale pop_if does nothing");
    TEST_ASSERT_FALSE_MESSAGE(bf_pop_if(&f, bf_tail_gen(&f)), "pop_if on a detached ring does nothing");

    // forged state: unread counter non-zero but no storage (must never dereference buf)
    f.unread = 1;
    TEST_ASSERT_EQUAL_UINT8(0, bf_peek(&f, out, sizeof(out)));
    TEST_ASSERT_EQUAL_UINT8(0, bf_peek_gen(&f, out, sizeof(out), &gen));
    bf_pop(&f);
    f.unread = 0;
    bf_attach(&f, store, sizeof(store));
}

// --- All-or-nothing attach (phoneRingsAttach) ---------------------------------

static int g_alloc_calls, g_alloc_fail_at, g_live, g_frees;
static void *test_alloc(size_t n)
{
    g_alloc_calls++;
    if (g_alloc_calls == g_alloc_fail_at)
        return NULL;
    g_live++;
    return malloc(n);
}
static void test_release(void *p)
{
    g_frees++;
    g_live--;
    free(p);
}
static void alloc_reset(int fail_at)
{
    g_alloc_calls = 0;
    g_alloc_fail_at = fail_at;
    g_live = 0;
    g_frees = 0;
}

static void test_attach_all_or_nothing(void)
{
    byte_fifo_t ra = {NULL, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    byte_fifo_t rb = {NULL, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    byte_fifo_t *const rings[2] = {&ra, &rb};
    const uint16_t caps[2] = {100, 300};

    // second allocation fails: first is returned, neither ring is touched
    alloc_reset(2);
    TEST_ASSERT_FALSE(bf_attach_all(rings, caps, 2, test_alloc, test_release));
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, g_live, "nothing leaked");
    TEST_ASSERT_FALSE(bf_has_storage(&ra));
    TEST_ASSERT_FALSE(bf_has_storage(&rb));
    TEST_ASSERT_TRUE(ra.buf == NULL && rb.buf == NULL);

    // first allocation fails
    alloc_reset(1);
    TEST_ASSERT_FALSE(bf_attach_all(rings, caps, 2, test_alloc, test_release));
    TEST_ASSERT_EQUAL_INT(0, g_live);
    TEST_ASSERT_FALSE(bf_has_storage(&ra));
    TEST_ASSERT_FALSE(bf_has_storage(&rb));

    // all succeed
    alloc_reset(0);
    TEST_ASSERT_TRUE(bf_attach_all(rings, caps, 2, test_alloc, test_release));
    TEST_ASSERT_EQUAL_INT(2, g_live);
    TEST_ASSERT_EQUAL_UINT16(100, ra.cap);
    TEST_ASSERT_EQUAL_UINT16(300, rb.cap);

    // idempotent: attached rings are skipped, no further allocation
    int calls = g_alloc_calls;
    TEST_ASSERT_TRUE(bf_attach_all(rings, caps, 2, test_alloc, test_release));
    TEST_ASSERT_EQUAL_INT(calls, g_alloc_calls);
    TEST_ASSERT_EQUAL_INT(2, g_live);

    // only the missing one is allocated; failure leaves the attached one untouched
    uint8_t x[10];
    fill(x, 10, 2);
    bf_push(&ra, x, 10);
    uint8_t *oldb = bf_detach(&rb);
    test_release(oldb);
    alloc_reset(1);
    g_live = 1; // ra's block still live
    TEST_ASSERT_FALSE(bf_attach_all(rings, caps, 2, test_alloc, test_release));
    TEST_ASSERT_EQUAL_INT(1, g_live);
    TEST_ASSERT_EQUAL_UINT16_MESSAGE(1, bf_unread(&ra), "attached ring keeps its frame on failure");
    TEST_ASSERT_FALSE(bf_has_storage(&rb));

    // detach_free releases both, idempotently
    alloc_reset(0);
    TEST_ASSERT_TRUE(bf_attach_all(rings, caps, 2, test_alloc, test_release));
    g_live = 2;
    bf_detach_free(rings, 2, test_release);
    TEST_ASSERT_EQUAL_INT(0, g_live);
    TEST_ASSERT_EQUAL_INT(2, g_frees);
    TEST_ASSERT_TRUE(ra.buf == NULL && rb.buf == NULL);
    bf_detach_free(rings, 2, test_release); // second call: no double free
    TEST_ASSERT_EQUAL_INT(2, g_frees);
}

// --- Sequence numbers (AppLink resume) ----------------------------------------

static void test_seq_counts_pushes_across_wrap(void)
{
    TEST_ASSERT_EQUAL_UINT32(1, bf_seq_next(&f));
    TEST_ASSERT_EQUAL_UINT32(1, bf_seq_oldest(&f));
    TEST_ASSERT_EQUAL_UINT32(1, bf_seq_tail(&f));
    uint8_t b[40];
    uint8_t out[64];
    // 64 B store, 21 B per frame: wraps and evicts several times.
    for (uint8_t i = 1; i <= 10; i++)
    {
        fill(b, 20, i);
        bf_push(&f, b, 20);
        TEST_ASSERT_EQUAL_UINT32((uint32_t)i + 1, bf_seq_next(&f));
        // newest frame is always readable under its own seq
        TEST_ASSERT_EQUAL_UINT8(20, bf_read_seq(&f, i, out, sizeof(out)));
        expect_frame(out, 20, i, "newest by seq");
    }
    // 3 frames fit (63 B): seqs 8..10 remain
    TEST_ASSERT_EQUAL_UINT16(3, bf_frames(&f));
    TEST_ASSERT_EQUAL_UINT32(8, bf_seq_oldest(&f));
    TEST_ASSERT_EQUAL_UINT32(8, bf_seq_tail(&f));
    for (uint8_t s = 8; s <= 10; s++)
    {
        TEST_ASSERT_EQUAL_UINT8(20, bf_read_seq(&f, s, out, sizeof(out)));
        expect_frame(out, 20, s, "history by seq");
    }
}

static void test_seq_after_eviction_read_and_unread(void)
{
    uint8_t b[40], out[64];
    for (uint8_t i = 1; i <= 3; i++)
    {
        fill(b, 20, i);
        bf_push(&f, b, 20);
    }
    bf_pop(&f); // seq 1 read
    TEST_ASSERT_EQUAL_UINT32(1, bf_seq_oldest(&f));
    TEST_ASSERT_EQUAL_UINT32(2, bf_seq_tail(&f));
    TEST_ASSERT_EQUAL_UINT8(20, bf_read_seq(&f, 1, out, sizeof(out))); // read, still history
    fill(b, 20, 4);
    TEST_ASSERT_EQUAL_INT(0, bf_push(&f, b, 20)); // evicts read seq 1
    TEST_ASSERT_EQUAL_UINT32(2, bf_seq_oldest(&f));
    TEST_ASSERT_EQUAL_UINT32(2, bf_seq_tail(&f));
    TEST_ASSERT_EQUAL_UINT8(0, bf_read_seq(&f, 1, out, sizeof(out)));
    TEST_ASSERT_EQUAL_UINT8(20, bf_read_seq(&f, 2, out, sizeof(out)));
    expect_frame(out, 20, 2, "seq 2 unchanged");
    fill(b, 20, 5);
    TEST_ASSERT_EQUAL_INT(1, bf_push(&f, b, 20)); // evicts UNREAD seq 2
    TEST_ASSERT_EQUAL_UINT32(3, bf_seq_oldest(&f));
    TEST_ASSERT_EQUAL_UINT32(3, bf_seq_tail(&f));
    TEST_ASSERT_EQUAL_UINT8(0, bf_read_seq(&f, 2, out, sizeof(out)));
    TEST_ASSERT_EQUAL_UINT8(20, bf_read_seq(&f, 5, out, sizeof(out)));
    expect_frame(out, 20, 5, "seq 5");
}

static void test_read_seq_future_zero_and_truncation(void)
{
    uint8_t b[40], out[64];
    fill(b, 10, 7);
    bf_push(&f, b, 10);
    TEST_ASSERT_EQUAL_UINT8(0, bf_read_seq(&f, 2, out, sizeof(out)));  // not yet pushed
    TEST_ASSERT_EQUAL_UINT8(0, bf_read_seq(&f, 0, out, sizeof(out)));
    TEST_ASSERT_EQUAL_UINT8(0, bf_read_seq(&f, 0xFFFFFFFFu, out, sizeof(out)));
    memset(out, 0, sizeof(out));
    TEST_ASSERT_EQUAL_UINT8(10, bf_read_seq(&f, 1, out, 4)); // full length, 4 copied
    TEST_ASSERT_EQUAL_UINT8(7, out[0]);
    TEST_ASSERT_EQUAL_UINT8(0, out[4]);
    TEST_ASSERT_EQUAL_UINT32(1, bf_seq_tail(&f));
    bf_pop(&f);
    TEST_ASSERT_EQUAL_UINT32(2, bf_seq_tail(&f)); // nothing unread -> next
    TEST_ASSERT_EQUAL_UINT32(2, bf_seq_next(&f));
    TEST_ASSERT_EQUAL_UINT32(1, bf_seq_oldest(&f));
}

static void test_pushed_survives_reset_detach_attach(void)
{
    uint8_t b[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    uint8_t out[16];
    bf_push(&f, b, 8);
    bf_push(&f, b, 8);
    bf_reset(&f);
    TEST_ASSERT_EQUAL_UINT32(3, bf_seq_next(&f));
    TEST_ASSERT_EQUAL_UINT32(3, bf_seq_oldest(&f));
    TEST_ASSERT_EQUAL_UINT8(0, bf_read_seq(&f, 2, out, sizeof(out)));
    bf_push(&f, b, 8);
    uint8_t *old = bf_detach(&f);
    TEST_ASSERT_EQUAL_UINT32(4, bf_seq_next(&f));
    TEST_ASSERT_EQUAL_UINT32(4, bf_seq_oldest(&f));
    TEST_ASSERT_EQUAL_UINT8(0, bf_read_seq(&f, 3, out, sizeof(out))); // no storage
    TEST_ASSERT_EQUAL_INT(-1, bf_push(&f, b, 8));                    // failed push
    TEST_ASSERT_EQUAL_UINT32(4, bf_seq_next(&f));
    bf_attach(&f, old, sizeof(store));
    TEST_ASSERT_EQUAL_UINT32(4, bf_seq_next(&f));
    bf_push(&f, b, 8);
    TEST_ASSERT_EQUAL_UINT32(5, bf_seq_next(&f));
    TEST_ASSERT_EQUAL_UINT8(8, bf_read_seq(&f, 4, out, sizeof(out)));
}

static void test_failed_push_does_not_count(void)
{
    uint8_t b[80] = {0};
    TEST_ASSERT_EQUAL_INT(-1, bf_push(&f, b, 0));
    TEST_ASSERT_EQUAL_INT(-1, bf_push(&f, b, 64)); // does not fit 64 B ring (needs 65)
    TEST_ASSERT_EQUAL_UINT32(1, bf_seq_next(&f));
    TEST_ASSERT_EQUAL_INT(0, bf_push(&f, b, 5));
    TEST_ASSERT_EQUAL_UINT32(2, bf_seq_next(&f));
}

static void test_peek_gen_seq_matches_peek_gen(void)
{
    uint8_t b[40], o1[64], o2[64];
    uint16_t g1 = 0, g2 = 0;
    uint32_t seq = 99;
    TEST_ASSERT_EQUAL_UINT8(0, bf_peek_gen_seq(&f, o2, sizeof(o2), &g2, &seq));
    for (uint8_t i = 1; i <= 5; i++)
    {
        fill(b, 20, i);
        bf_push(&f, b, 20);
    }
    bf_pop(&f); // seq 3 is oldest unread? frames 3..5 remain, tail on 3
    uint8_t l1 = bf_peek_gen(&f, o1, sizeof(o1), &g1);
    lock_calls = 0;
    uint8_t l2 = bf_peek_gen_seq(&f, o2, sizeof(o2), &g2, &seq);
    TEST_ASSERT_EQUAL_INT(1, lock_calls);
    TEST_ASSERT_EQUAL_INT(0, lock_depth);
    TEST_ASSERT_EQUAL_UINT8(l1, l2);
    TEST_ASSERT_EQUAL_UINT16(g1, g2);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(o1, o2, l1);
    TEST_ASSERT_EQUAL_UINT32(bf_seq_tail(&f), seq);
    expect_frame(o2, 20, (uint8_t)seq, "frame matches its seq");
}

static void test_seq_functions_take_the_lock_once(void)
{
    uint8_t o[8];
    uint16_t g;
    uint32_t s;
    lock_calls = 0; bf_seq_oldest(&f); TEST_ASSERT_EQUAL_INT(1, lock_calls);
    lock_calls = 0; bf_seq_tail(&f);   TEST_ASSERT_EQUAL_INT(1, lock_calls);
    lock_calls = 0; bf_seq_next(&f);   TEST_ASSERT_EQUAL_INT(1, lock_calls);
    lock_calls = 0; bf_read_seq(&f, 1, o, sizeof(o)); TEST_ASSERT_EQUAL_INT(1, lock_calls);
    lock_calls = 0; bf_peek_gen_seq(&f, o, sizeof(o), &g, &s); TEST_ASSERT_EQUAL_INT(1, lock_calls);
    TEST_ASSERT_EQUAL_INT(0, lock_depth);
}

// --- bf_read_seq read hint ---------------------------------------------------------------

// Reference: the frame with this seq has length 5 + seq % 11 and content seed = seq.
// A server upload is a 36 byte header plus a radio frame of up to 255 bytes. Every way through the ring
// (peek, pop, history, sequence number, eviction, wrap) must give a long frame back whole, next to short ones.
static void test_frames_over_255_bytes_stay_whole(void)
{
    static uint8_t big[1024], a[291], out[300];
    static const uint16_t LEN[] = {254, 255, 256, 291, 12, 291, 255, 30};
    byte_fifo_t r = BYTE_FIFO_INIT(big);
    for (int round = 0; round < 40; round++)   // 1024 bytes: wraps and evicts at many offsets
    {
        const uint16_t n = LEN[round % 8];
        for (uint16_t i = 0; i < n; i++)
            a[i] = (uint8_t)(round * 7 + i + i / 256);
        TEST_ASSERT_TRUE(bf_push(&r, a, n) >= 0);

        memset(out, 0, sizeof(out));
        TEST_ASSERT_EQUAL_UINT16(n, bf_read_seq(&r, bf_seq_next(&r) - 1, out, sizeof(out)));
        TEST_ASSERT_EQUAL_UINT8_ARRAY(a, out, n);

        bf_iter_t it;
        bf_iter_begin(&r, &it);
        uint16_t last = 0, count = 0, used = 0;
        while (uint16_t l = bf_iter_next(&r, &it, out, sizeof(out)))
        {
            TEST_ASSERT_EQUAL_UINT16(LEN[(round + 1 - bf_frames(&r) + count) % 8], l);
            last = l;
            used = (uint16_t)(used + l + (l < 255 ? 1 : 2));
            count++;
        }
        TEST_ASSERT_EQUAL_UINT16(bf_frames(&r), count);
        TEST_ASSERT_EQUAL_UINT16(bf_used(&r), used);
        TEST_ASSERT_EQUAL_UINT16(n, last);
        TEST_ASSERT_EQUAL_UINT8_ARRAY(a, out, n);

        if (round % 3 == 0)   // the reader falls behind, so some evictions hit unread frames
            continue;
        uint16_t gen;
        const uint16_t want = LEN[(round + 1 - bf_unread(&r)) % 8];
        TEST_ASSERT_EQUAL_UINT16(want, bf_peek_gen(&r, out, sizeof(out), &gen));
        TEST_ASSERT_TRUE(bf_pop_if(&r, gen));
    }
    TEST_ASSERT_EQUAL_INT(-1, bf_push2(&r, a, 291, a, 220));   // 511: more than the length field holds
}

static uint8_t ref_len(uint32_t seq) { return (uint8_t)(5 + seq % 11); }

static void push_ref(uint32_t seq)
{
    uint8_t b[32];
    fill(b, ref_len(seq), (uint8_t)seq);
    bf_push(&f, b, ref_len(seq));
}

static void expect_seq(uint32_t seq)
{
    uint8_t out[32];
    TEST_ASSERT_EQUAL_UINT8(ref_len(seq), bf_read_seq(&f, seq, out, sizeof(out)));
    expect_frame(out, ref_len(seq), (uint8_t)seq, "read_seq content");
}

static void test_read_seq_sequential_is_one_step_per_frame(void)
{
    for (uint32_t s = 1; s <= 5; s++)
        push_ref(s);
    TEST_ASSERT_EQUAL_UINT16(5, bf_frames(&f));
    bf_test_scan_steps = 0;
    expect_seq(5); // first call walks 4 frames from oldest
    TEST_ASSERT_EQUAL_UINT32(4, bf_test_scan_steps);
    bf_test_scan_steps = 0;
    for (uint32_t s = 1; s <= 5; s++)
        expect_seq(s);
    // The hint points at the next frame itself: consecutive reads cost 0 steps (the scan costs 0+1+2+3+4).
    TEST_ASSERT_EQUAL_UINT32(0, bf_test_scan_steps);
}

static void test_read_seq_hint_matches_scan_across_wrap_and_eviction(void)
{
    uint32_t next = 1;
    uint8_t out[32];
    for (int round = 0; round < 40; round++)
    {
        push_ref(next++);
        uint32_t first = bf_seq_oldest(&f), last = bf_seq_next(&f) - 1;
        // forward replay (hint path), then backwards (scan path), then forward again
        for (uint32_t s = first; s <= last; s++)
            expect_seq(s);
        for (uint32_t s = last; s >= first && s != 0; s--)
            expect_seq(s);
        for (uint32_t s = first; s <= last; s++)
            expect_seq(s);
        // evicted and future seqs stay 0
        if (first > 1)
            TEST_ASSERT_EQUAL_UINT8(0, bf_read_seq(&f, first - 1, out, sizeof(out)));
        TEST_ASSERT_EQUAL_UINT8(0, bf_read_seq(&f, last + 1, out, sizeof(out)));
    }
}

static void test_read_seq_hint_survives_push_and_dies_on_eviction(void)
{
    uint32_t next = 1;
    for (; next <= 3; next++)
        push_ref(next);
    expect_seq(1);
    expect_seq(2);
    push_ref(next++); // no eviction (64 B fits 4 frames of this size): hint stays usable
    TEST_ASSERT_EQUAL_UINT32(1, bf_seq_oldest(&f));
    bf_test_scan_steps = 0;
    expect_seq(3);
    TEST_ASSERT_EQUAL_UINT32(0, bf_test_scan_steps);
    // push until seq 2 (the next hint) and several more are evicted, then read
    while (bf_seq_oldest(&f) <= 4)
        push_ref(next++);
    TEST_ASSERT_TRUE(bf_seq_oldest(&f) > 4);
    uint8_t out[32];
    TEST_ASSERT_EQUAL_UINT8(0, bf_read_seq(&f, 4, out, sizeof(out)));
    for (uint32_t s = bf_seq_oldest(&f); s < next; s++)
        expect_seq(s);
}

static void test_read_seq_hint_invalid_after_reset_and_pop_keeps_it(void)
{
    for (uint32_t s = 1; s <= 3; s++)
        push_ref(s);
    expect_seq(1);
    bf_pop(&f); // history unchanged
    expect_seq(2);
    expect_seq(3);
    bf_reset(&f);
    uint8_t out[32];
    TEST_ASSERT_EQUAL_UINT8(0, bf_read_seq(&f, 4, out, sizeof(out)));
    push_ref(4);
    push_ref(5);
    expect_seq(5);
    expect_seq(4);
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_empty_ring);
    RUN_TEST(test_push_peek_pop_in_order);
    RUN_TEST(test_push2_concatenates_two_parts);
    RUN_TEST(test_peek_truncates_but_reports_full_length);
    RUN_TEST(test_rejects_zero_and_oversize);
    RUN_TEST(test_frame_wraps_around_the_end);
    RUN_TEST(test_many_wraps_keep_order);
    RUN_TEST(test_eviction_moves_tail_and_counts_unread);
    RUN_TEST(test_eviction_of_read_history_is_free);
    RUN_TEST(test_tail_gen_detects_eviction_during_send);
    RUN_TEST(test_old_peek_then_gen_pops_unsent_frame);
    RUN_TEST(test_peek_gen_and_pop_if_keep_unsent_frame);
    RUN_TEST(test_peek_gen_and_pop_if_take_the_lock);
    RUN_TEST(test_history_iterates_oldest_to_newest_including_read);
    RUN_TEST(test_history_stops_after_eviction_mid_walk);
    RUN_TEST(test_unread_counts_frames_used_counts_bytes);
    RUN_TEST(test_reset_clears_everything);
    RUN_TEST(test_iter_begin_reads_under_lock);
    RUN_TEST(test_config_burst_fits_3072_not_2048);
    RUN_TEST(test_detached_ring_is_empty_and_drops);
    RUN_TEST(test_reattach_works_again);
    RUN_TEST(test_detach_and_attach_take_the_lock);
    RUN_TEST(test_push_cap_check_is_under_lock);
    RUN_TEST(test_detach_is_idempotent);
    RUN_TEST(test_attach_twice_resets_and_keeps_last_storage);
    RUN_TEST(test_readers_and_stale_gen_on_detached_ring);
    RUN_TEST(test_attach_all_or_nothing);
    RUN_TEST(test_seq_counts_pushes_across_wrap);
    RUN_TEST(test_seq_after_eviction_read_and_unread);
    RUN_TEST(test_read_seq_future_zero_and_truncation);
    RUN_TEST(test_pushed_survives_reset_detach_attach);
    RUN_TEST(test_failed_push_does_not_count);
    RUN_TEST(test_peek_gen_seq_matches_peek_gen);
    RUN_TEST(test_seq_functions_take_the_lock_once);
    RUN_TEST(test_read_seq_sequential_is_one_step_per_frame);
    RUN_TEST(test_read_seq_hint_matches_scan_across_wrap_and_eviction);
    RUN_TEST(test_read_seq_hint_survives_push_and_dies_on_eviction);
    RUN_TEST(test_read_seq_hint_invalid_after_reset_and_pop_keeps_it);
    RUN_TEST(test_frames_over_255_bytes_stay_whole);
    return UNITY_END();
}
