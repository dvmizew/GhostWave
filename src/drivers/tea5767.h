#ifndef GHOSTWAVE_DRIVERS_TEA5767_H
#define GHOSTWAVE_DRIVERS_TEA5767_H

#include <stdint.h>
#include <Wire.h>
#include "config.h"
#include "types.h"

struct FmReading {
    uint8_t level;
    uint8_t ifCount;
    bool    stereo;
    bool    validIf;
    bool    ready;
    bool    bandLimit;
};

struct TeaDiagInfo {
    uint8_t  i2cAddr;
    uint8_t  sdaPin;
    uint8_t  sclPin;
    uint32_t clockHz;
    bool     initialized;
    bool     online;
    uint8_t  lastError;
    uint16_t txErrors;
    uint16_t rxErrors;
    uint16_t busRecoveries;
    bool     hasTx;
    bool     hasRx;
    uint8_t  lastTx[5];
    uint8_t  lastRx[5];
};

class TEA5767Driver {
public:
    explicit TEA5767Driver(TwoWire &wire = Wire1, uint8_t i2cAddr = TEA5767_I2C_ADDR);

    bool init();

    // High-Side LO Injection: PLL = 4 * (f_RF + 225 kHz) / 32.768 kHz
    bool      tune(float freqMHz, bool mute = false, bool mono = false,
                   bool softMute = true, bool hcc = true, bool snc = true);
    void      setMute(bool mute);
    void      setMono(bool mono);
    void      setDsp(bool softMute, bool hcc, bool snc);
    void      setBand(uint8_t band);
    uint8_t   getBand() const { return m_fmBand; }
    uint8_t   getBinCount() const { return (m_fmBand == FM_BAND_EXT) ? GHOSTWAVE_FM_EXT_BINS : GHOSTWAVE_FM_BINS; }
    float     getFreqStart() const { return (m_fmBand == FM_BAND_EXT) ? GHOSTWAVE_FM_EXT_START : GHOSTWAVE_FM_FREQ_START; }
    float     getFreqSpan() const { return (m_fmBand == FM_BAND_EXT) ? GHOSTWAVE_FM_EXT_SPAN : GHOSTWAVE_FM_FREQ_SPAN; }
    bool      seek(bool seekUp, float &outFoundFreq);

    FmReading readReading(float freqMHz, bool highSide = true, uint32_t settleUs = TEA5767_SETTLE_DELAY_US);
    FmReading readCurrentStatus();
    uint8_t   readLevel(float freqMHz);

    // 103-bin FM sweep (87.5-108.0 MHz) with 100 kHz peak refinement & image rejection
    void sweep(uint8_t *outRssi, FmStationRecord *outStations = nullptr,
               uint8_t *outStationCount = nullptr, uint8_t maxStations = 0);

    uint8_t getLastError() const { return m_lastError; }
    float   getCurrentFrequency() const { return m_currentFreq; }
    bool    isMuted() const { return m_isMuted; }
    bool    isMono() const { return m_isMono; }
    void    getDiagnostics(TeaDiagInfo &out) const;

private:
    TwoWire &m_wire;
    uint8_t  m_i2cAddr;
    uint8_t  m_lastError;
    bool     m_initialized;
    bool     m_online;
    uint16_t m_txErrors;
    uint16_t m_rxErrors;
    uint16_t m_busRecoveries;
    bool     m_hasTx;
    bool     m_hasRx;
    uint8_t  m_lastTx[5];
    uint8_t  m_lastRx[5];
    float    m_currentFreq;
    bool     m_isMuted;
    bool     m_isMono;
    bool     m_softMute;
    bool     m_hcc;
    bool     m_snc;
    uint8_t  m_fmBand;
    uint8_t  m_sweepCursor;
    uint8_t  m_bandRssi[GHOSTWAVE_FM_MAX_BINS];
    uint8_t  m_bandIf[GHOSTWAVE_FM_MAX_BINS];
    uint8_t  m_bandStereo[(GHOSTWAVE_FM_MAX_BINS + 7) / 8];
};

#endif // GHOSTWAVE_DRIVERS_TEA5767_H
