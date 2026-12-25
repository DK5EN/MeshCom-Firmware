#include "nrf52_radio.h"

#include <configuration.h>

#include <LoRaWan-Arduino.h> // includes radio/radio.h which defines Radio

#include "mc5_radio.h"   // MC5-PIGGY-01 wave 3: MC5_NRF builds only, otherwise this file is unchanged
#include <mesh_log.h>
#if MC5_NRF
#include <loop_functions_extern.h>   // tx_is_active, iReceiveTimeOutTime, bSPI_ETH_Active, bPendingRadioRx, ch_util_tx_start
#include <lora_functions.h>          // csma_reset
#include <lora_setchip.h>            // lora_setchip_meshcom
#include <lora_syncword.h>
#include <meshcom_settings.h>
#include <debugconf.h>
#endif

extern bool bBOOSTEDGAIN;

#if MC5_NRF
// ---- RAK4631 MeshCom 5 (wave 3) ----------------------------------------------------------------------------------------
// What the library does (SX126x-Arduino, src/radio/sx126x/radio.cpp), checked for this design:
//  - RadioSetRxConfig (:723) and RadioSetTxConfig (:860) both write the ONE shared SX126x.ModulationParams/PacketParams
//    and push them to the chip (SetModulationParams/SetPacketParams, :837-838 / :954-955): the one called last decides
//    what the chip uses for RX and TX alike. RadioSetTxConfig calls RadioStandby() first (:952), SetRxConfig (LoRa branch) does not.
//  - The sync word is a chip register (REG_LR_SYNCWORD, RadioSetCustomSyncWord :1253). SetStandby (sx126x.cpp:240) and SetRx
//    (sx126x.cpp:273) only send their opcode; SetPacketType (sx126x.cpp:467) is the same LoRa type: the register survives
//    Standby, Rx, TX and SetTxConfig. It is written again after every profile change anyway.
//  - RadioSend (:1039) takes the PayloadLength from the shared PacketParams and arms TxTimeoutTimer with the TxTimeout of the
//    last SetTxConfig (the 3000 ms default is replaced for the copy, see MC5_NRF_TX_TIMEOUT_MS). RadioOnTxTimeoutIrq ends in
//    Standby+Sleep (warm start): the restore below starts with Standby, which wakes the chip.
//  - RadioInit (a chip reset) is not needed for a switch; the frequency is the same in both profiles.
// getPower() without its debug line: this code also runs inside critical sections, where printing can hang the node.
static int8_t mc5NrfPower(void)
{
    const int p = meshcom_settings.node_power;
    return (int8_t)(p > TX_POWER_MAX ? TX_POWER_MAX : (p < TX_POWER_MIN ? TX_POWER_MIN : p));
}

static void mc5NrfApply(bool five, uint32_t txTimeoutMs)
{
    uint32_t sf = (uint32_t)meshcom_settings.node_sf;
    uint8_t cr = (uint8_t)meshcom_settings.node_cr;     // library units: 1 = 4/5
    uint16_t pre = (uint16_t)meshcom_settings.node_preamplebits;
    uint8_t sync = SYNC_WORD_SX127x;
    if(five && mc5SfFor5(meshcom_settings.node_sf) == 0)
    {
        five = false;               // spreading factor just changed: the radio command still waiting sets listen back to 4
    }
    if(five)
    {
        sf = mc5SfFor5(meshcom_settings.node_sf);
        cr = 1;
        pre = 8;
        sync = g_mc5.sync;
    }
    Radio.Standby();
    Radio.SetRxConfig(MODEM_LORA, (uint32_t)meshcom_settings.node_bw, sf, cr, 0, pre, LORA_SYMBOL_TIMEOUT, LORA_FIX_LENGTH_PAYLOAD_ON, 0,
                      true, 0, 0, LORA_IQ_INVERSION_ON, true);
    // CAD parameters follow the profile: the MeshCom 5 scan uses the detection peak recommended for its (lower) spreading factor, the
    // MeshCom 4 scan the configured one (as set up at the radio init). Written here so no scan depends on what the chip kept.
    // The library's SetCadParams leaves its cached operating mode at CAD; the SetTxConfig behind it starts with Standby and corrects it.
    Radio.SetCadParams(LORA_CAD_04_SYMBOL, five ? mc5CadDetPeak((uint8_t)sf, RADIOLIB_SX126X_DETPEAK) : RADIOLIB_SX126X_DETPEAK,
                       RADIOLIB_SX126X_DETMIN, LORA_CAD_ONLY, 0);
    Radio.SetTxConfig(MODEM_LORA, mc5NrfPower(), 0, (uint32_t)meshcom_settings.node_bw, sf, cr, pre, LORA_FIX_LENGTH_PAYLOAD_ON, true, 0, 0,
                      LORA_IQ_INVERSION_ON, txTimeoutMs);
    Radio.SetCustomSyncWord(loraSyncWordSx126x(sync));
    g_mc5NrfProfile = five ? 5 : 4;
}

// The copy: only the TX side changes (SetTxConfig pushes the shared parameters to the chip), no receive follows.
// txTimeoutMs: the chip send timeout, the airtime of the frame plus margin (mc5TxTimeoutMs / mc5AppTxTimeoutMs).
static bool mc5NrfApplyCopy(uint32_t txTimeoutMs)
{
    const uint8_t sf = mc5SfFor5(meshcom_settings.node_sf);
    if(sf == 0)
        return false;
    Radio.Standby();
    Radio.SetTxConfig(MODEM_LORA, mc5NrfPower(), 0, (uint32_t)meshcom_settings.node_bw, sf, 1, 8, LORA_FIX_LENGTH_PAYLOAD_ON, true, 0, 0,
                      LORA_IQ_INVERSION_ON, txTimeoutMs);
    Radio.SetCustomSyncWord(loraSyncWordSx126x(g_mc5.sync));
    g_mc5NrfProfile = 5;
    return true;
}

void mc5NrfEnterMc4(void)
{
    if(g_mc5NrfProfile == 5 && !mc5NrfInPhase(g_mc5NrfState))
        mc5NrfApply(false, TX_TIMEOUT_VALUE);
}

// Listening for 5: the chip goes to the profile of the next scan (4 or 5), CAD parameters included (mc5NrfApply). Scans and the
// switch run in the loop task; a phase (MeshCom 4 send + copy) owns the chip and is never interrupted by one.
void mc5NrfScanProfile(uint8_t prof)
{
    if(mc5NrfInPhase(g_mc5NrfState))
        return;
    if(g_mc5NrfProfile != 0 && g_mc5NrfProfile != prof)     // 0: the LoRa APRS profile is on, its own reset restores
        mc5NrfApply(prof == MC5_SCAN_LAST, TX_TIMEOUT_VALUE);
}

bool mc5NrfReceiveGuard(void)
{
    if(mc5NrfInPhase(g_mc5NrfState))
    {
        bPendingRadioRx = true;     // not lost: the end of the phase starts the receive
        return true;
    }
    const uint8_t want = mc5Listen5() ? 5 : 4;
    const uint8_t cur = g_mc5NrfProfile;
    if(cur != 0 && cur != want)     // 0: the LoRa APRS profile is on, its own reset restores
        mc5NrfApply(want == 5, TX_TIMEOUT_VALUE);
    return false;
}

// End of every send that took the loop path: explicit idle profile, receive, then the gates open (tx_is_active last, as OnTxDone).
// Loop task only.
static void mc5NrfFinish(bool chipTouched)
{
    mc5SeqDrop(g_mc5.seq);
    if(chipTouched)
        mc5NrfApply(mc5Listen5(), TX_TIMEOUT_VALUE);    // restore before the receive
    g_mc5NrfState = MC5N_IDLE;                          // the guard in startRadioReceive() lets the receive through
    bPendingRadioRx = false;
    if(g_mc5NrfDirty)
    {
        g_mc5NrfDirty = false;
        if(!lora_setchip_meshcom())                     // a radio command came during the send: all settings, frequency too
            startRadioReceive();
    }
    else
        startRadioReceive();
    iReceiveTimeOutTime = millis();
    csma_reset();
    tx_is_active = false;
}

// State MC4 send-done seen: decide, and start the copy.
static void mc5NrfBegin(void)
{
    const uint32_t now = (uint32_t)millis();
    uint32_t waitMs = 0;
    const Mc5SeqAct a = mc5SeqTxDone(g_mc5.seq, now, now - g_mc5IrqMs, g_mc5.gap, &waitMs);
    if(a == MC5S_NONE || a == MC5S_LATE)
    {
        if(a == MC5S_LATE)
        {
            g_mc5.late++;
            mc5LogSkip("late");
        }
        mc5NrfFinish(false);
        return;
    }
    // the chip timeout and the phase deadline follow the airtime of this copy (255 bytes need 2.3 s at SF11 / BW125 in the MeshCom 5 profile)
    const uint32_t air = mc5AirMs(g_mc5.len5);
    mc5SeqSetAir(g_mc5.seq, air);
    const bool profileOk = mc5NrfApplyCopy(mc5TxTimeoutMs(air));
    const uint32_t spent = (uint32_t)millis() - now;
    if(waitMs > spent)
        delay(waitMs - spent);
    ch_util_tx_start = millis();        // MeshCom 5 airtime is booked by OnTxDone, the gap is not in it
    if(profileOk)
    {
        g_mc5NrfState = MC5N_MC5_AIR;   // before the send: its send-done interrupt tells the two frames apart by this
        vTaskSuspendAll();              // as the MeshCom 4 send in doTX() (N-16)
        Radio.Send(g_mc5.copy, (uint8_t)g_mc5.len5);
        xTaskResumeAll();
    }
    const uint32_t startMs = (uint32_t)millis();
    if(mc5SeqStartResult(g_mc5.seq, profileOk) == MC5S_END_ERROR)
    {
        g_mc5.errors++;
        mc5LogSkip("txerr");
        mc5NrfFinish(true);
        return;
    }
    mc5LogTx(startMs - g_mc5IrqMs);
}

// ---- Own frames of types 16 to 31 (MC5-APP-01 wave 3) ------------------------------------------------------------------------
// Loop task: the channel scan came back free, the chip is in the MeshCom 5 profile (listening for 5): no profile switch, no MeshCom 4
// frame before it. States: IDLE -> APP_AIR (loop, before the send call) -> APP_DONE or APP_FAIL (radio task, OnTxDone / OnTxTimeout)
// -> loop ends it (mc5NrfFinish) -> IDLE. The frame sits in g_mc5.copy (a copy phase never runs at the same time).
static bool s_appChipTouched = false;     // the chip send timeout was raised for a long frame: the end restores the idle settings

bool mc5NrfAppSend(void)
{
    if(g_mc5NrfState != MC5N_IDLE || g_mc5NrfProfile != 5 || !mc5Listen5())
        return false;
    const size_t n = mc5AppTxTake(g_mc5.copy, sizeof(g_mc5.copy));
    if(n == 0)
        return false;
    const uint32_t air = mc5AirMs(n);
    if(air == 0)    // no MeshCom 5 profile for this SF any more: the frame goes back
    {
        mc5AppTxEnded(false, (uint32_t)millis());
        return false;
    }
    s_appChipTouched = false;
    const uint32_t to = mc5AppTxTimeoutMs(air);
    if(to > TX_TIMEOUT_VALUE)       // the idle chip timeout is shorter than this frame: raise it (same profile, only the TX side)
        s_appChipTouched = mc5NrfApplyCopy(to);
    g_mc5.appLen = (uint16_t)n;
    g_mc5.appBusy = 0;
    mc5LogAppTx(n, air);
    tx_is_active = true;
    ch_util_tx_start = millis();            // OnTxDone / OnTxTimeout book the airtime
    mc5AppSendBegin(g_mc5.app, (uint32_t)millis(), air);
    g_mc5NrfState = MC5N_APP_AIR;           // before the send: its send-done interrupt moves this state
    vTaskSuspendAll();                      // as the MeshCom 4 send in doTX() (N-16)
    Radio.Send(g_mc5.copy, (uint8_t)n);
    xTaskResumeAll();
    return true;
}

static void mc5NrfAppEnd(Mc5AppAct a)
{
    const bool sent = a == MC5A_END_SENT;
    const char *how = sent ? "sent" : (a == MC5A_END_DEADLINE ? "deadline" : "error");
    if(sent)
        g_mc5.appSent++;
    else
    {
        g_mc5.appErr++;
        if(a == MC5A_END_DEADLINE)
            g_mc5.appDeadline++;
    }
    mlog('I', "mc5.tx_end res=%s len=%u", how, (unsigned)g_mc5.appLen);
    mc5AppTxEnded(sent, (uint32_t)millis());
    g_mc5.app.active = false;
    mc5NrfFinish(s_appChipTouched || !sent);    // after a failure the chip is brought back to the idle settings in any case
    s_appChipTouched = false;
}

static void mc5NrfAppService(uint8_t st)
{
    if(st == MC5N_APP_FAIL && (uint32_t)(millis() - g_mc5IrqMs) < 10)   // the driver still puts the chip to sleep after the callback
        return;
    const Mc5AppAct a = mc5AppSendStep(g_mc5.app, (uint32_t)millis(), st == MC5N_APP_DONE, st == MC5N_APP_FAIL);
    if(a != MC5A_WAIT)      // a state without a running send (NONE) ends as an error: never stay in the phase
        mc5NrfAppEnd(a == MC5A_NONE ? MC5A_END_ERROR : a);
}

bool mc5NrfService(void)
{
    static bool busy = false;
    const uint8_t st = g_mc5NrfState;
    if(!mc5NrfInPhase(st))
    {
        // Nothing on air: apply a radio command that came during a send, and leave the LoRa APRS profile if OnTxDone could not
        // (Ethernet held the bus). Otherwise the next MeshCom 4 frame and its copy would go out on the APRS frequency.
        if((g_mc5NrfDirty || bSetLoRaAPRS) && st == MC5N_IDLE && !tx_is_active)
        {
            g_mc5NrfDirty = false;
            bSetLoRaAPRS = false;
            lora_setchip_meshcom();
        }
        return false;
    }
    // bSPI_ETH_Active is not checked: it keeps the radio task off the bus. This is the loop task, which calls here between two
    // Ethernet transactions (web wait), as for the channel scan and the MeshCom 4 send; waiting would leave the node deaf for
    // the whole page.
    if(busy)
        return true;
    if(st == MC5N_MC5_FAIL && (uint32_t)(millis() - g_mc5IrqMs) < 10)   // the driver still puts the chip to sleep after the callback
        return true;
    busy = true;
    if(st >= MC5N_APP_AIR)
        mc5NrfAppService(st);
    else if(st == MC5N_TXDONE4)
        mc5NrfBegin();
    else if(st == MC5N_MC5_FAIL)
    {
        g_mc5.errors++;
        mc5LogSkip("txerr");
        mc5NrfFinish(true);
    }
    else
    {
        const Mc5SeqAct a = mc5SeqStep(g_mc5.seq, (uint32_t)millis(), st == MC5N_MC5_DONE);
        if(a == MC5S_END_SENT)
        {
            g_mc5.sent++;
            mc5NrfFinish(true);
        }
        else if(a == MC5S_END_DEADLINE)
        {
            g_mc5.errors++;
            g_mc5.deadline++;
            mc5LogSkip("deadline");
            mc5NrfFinish(true);
        }
    }
    busy = false;
    return true;
}
#endif

void startRadioReceive()
{
#if MC5_NRF
    if(mc5NrfReceiveGuard())    // phase running: the pending receive is started at its end
        return;
#endif
    if (bBOOSTEDGAIN)
    {
        Radio.RxBoosted(RX_TIMEOUT_VALUE);
    }
    else
    {
        Radio.Rx(RX_TIMEOUT_VALUE);
    }
}

// LRF W1c: read-only diagnostic snapshot for RX_SILENCE. GetStatus (0xC0), GetIrqStatus (0x12),
// GetDeviceErrors (0x17) and GetRssiInst (0x15) are plain SPI reads; none changes the chip mode,
// clears IRQ flags or clears errors (the clear commands are separate opcodes), so RX stays armed.
// Caller: loop task inside taskENTER_CRITICAL()/taskEXIT_CRITICAL(); never from an ISR or OnRxDone.
void radioDiagRead(RadioDiag *d)
{
    d->drv_mode = (uint8_t)SX126xGetOperatingMode(); // cached driver variable, not a chip read
    // Every SX126xReadCommand() first runs SX126xCheckDeviceReady(), which WAKES the chip when the
    // driver believes it sleeps (MODE_SLEEP, MODE_RX_DC; e.g. after a TX timeout). The diagnostic
    // must not change the state it reports, so no SPI read then: chip_mode = RADIO_DIAG_CHIP_SLEEP.
    if (d->drv_mode == MODE_SLEEP || d->drv_mode == MODE_RX_DC)
    {
        d->status = 0;
        d->chip_mode = RADIO_DIAG_CHIP_SLEEP;
        d->irq = 0;
        d->err = 0;
        d->rssi_inst = 0;
        return;
    }
    RadioStatus_t st = SX126xGetStatus();
    d->status = st.Value;
    d->chip_mode = st.Fields.ChipMode;           // from the chip, status bits 6:4
    d->irq = SX126xGetIrqStatus();
    // The library copies the two error bytes MSB first into a little-endian uint16_t
    // (RadioError_t.Value = LSB<<8 | MSB); swap back so err= shows the datasheet value.
    const uint16_t e = SX126xGetDeviceErrors().Value;
    d->err = (uint16_t)((e >> 8) | (e << 8));
    d->rssi_inst = SX126xGetRssiInst();
}

const char *radioChipModeName(uint8_t chip_mode)
{
    switch (chip_mode)
    {
    case 2: return "stby_rc";
    case 3: return "stby_xosc";
    case 4: return "fs";
    case 5: return "rx";
    case 6: return "tx";
    case RADIO_DIAG_CHIP_SLEEP: return "sleep";
    default: return "unk";
    }
}

const char *radioDrvModeName(uint8_t drv_mode)
{
    switch (drv_mode)
    {
    case 0: return "sleep";
    case 1: return "stby_rc";
    case 2: return "stby_xosc";
    case 3: return "fs";
    case 4: return "tx";
    case 5: return "rx";
    case 6: return "rx_dc";
    case 7: return "cad";
    default: return "unk";
    }
}
