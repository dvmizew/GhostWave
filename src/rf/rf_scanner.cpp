/**
 * @file rf_scanner.cpp
 * @brief Core 1 RF Scanner Task Implementation
 */

#include "rf/rf_scanner.h"
#include "config.h"
#include "drivers/tea5767.h"
#include "rf/wifi_sniffer.h"
#include "rf/ble_scanner.h"
#include <Arduino.h>
#include <string.h>

static RFScannerContext s_rf_ctx;
static TEA5767Driver    s_tea5767(Wire1);
static TaskHandle_t     s_rf_task_handle = nullptr;
static TeaDiagInfo      s_tea_diag_cache = {};

static volatile SystemOpMode s_current_mode   = OP_MODE_SWEEP;
static volatile float        s_req_tune_freq  = 0.0f;
static volatile bool         s_tune_pending   = false;
static volatile bool         s_seek_pending   = false;
static volatile bool         s_seek_direction = true;
static volatile bool         s_mute_pending   = false;
static volatile bool         s_req_mute       = false;
static volatile bool         s_mono_pending   = false;
static volatile bool         s_req_mono       = false;
static volatile bool         s_dsp_pending    = false;
static volatile bool         s_req_soft_mute  = true;
static volatile bool         s_req_hcc        = true;
static volatile bool         s_req_snc        = true;
static volatile bool         s_fm_enabled     = true;
static volatile uint8_t      s_fm_band        = FM_BAND_EU;
static volatile bool         s_fm_band_pending = false;

void rf_scanner_set_mode(SystemOpMode mode) {
    s_current_mode = mode;
}

void rf_scanner_tune(float freqMHz) {
    s_req_tune_freq = freqMHz;
    s_tune_pending = true;
    s_current_mode = OP_MODE_TUNER;
}

void rf_scanner_set_mute(bool mute) {
    s_req_mute = mute;
    s_mute_pending = true;
}

void rf_scanner_set_mono(bool mono) {
    s_req_mono = mono;
    s_mono_pending = true;
}

void rf_scanner_set_dsp(bool softMute, bool hcc, bool snc) {
    s_req_soft_mute = softMute;
    s_req_hcc = hcc;
    s_req_snc = snc;
    s_dsp_pending = true;
}

void rf_scanner_set_fm_enabled(bool enabled) {
    s_fm_enabled = enabled;
}

void rf_scanner_set_fm_band(uint8_t band) {
    s_fm_band = (band == FM_BAND_EXT) ? FM_BAND_EXT : FM_BAND_EU;
    s_fm_band_pending = true;
}

uint8_t rf_scanner_get_fm_band() {
    return s_fm_band;
}

void rf_scanner_seek(bool seekUp) {
    s_seek_direction = seekUp;
    s_seek_pending = true;
    s_current_mode = OP_MODE_TUNER;
}

static volatile uint8_t s_bug_sensitivity = 7;
static volatile uint8_t s_wifi_lock_channel = 0;

void rf_scanner_set_bug_sensitivity(uint8_t minLevel) {
    s_bug_sensitivity = minLevel;
}

void rf_scanner_set_wifi_lock(uint8_t channel) {
    s_wifi_lock_channel = (channel <= GHOSTWAVE_WIFI_CHANNELS) ? channel : 0;
}

SystemOpMode rf_scanner_get_mode() {
    return s_current_mode;
}

TaskHandle_t rf_scanner_get_task_handle() {
    return s_rf_task_handle;
}

bool rf_scanner_is_fm_enabled() {
    return s_fm_enabled;
}

uint8_t rf_scanner_get_wifi_lock() {
    return s_wifi_lock_channel;
}

void rf_scanner_get_tea_diag(TeaDiagInfo &out) {
    if (s_rf_ctx.snapshotMutex != nullptr &&
        xSemaphoreTake(s_rf_ctx.snapshotMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        out = s_tea_diag_cache;
        xSemaphoreGive(s_rf_ctx.snapshotMutex);
    } else {
        memset(&out, 0, sizeof(out));
    }
}

static void publishSnapshot(RFScannerContext *ctx, const SpectrumSnapshot &localSnapshot) {
    if (ctx != nullptr && ctx->snapshotMutex != nullptr &&
        xSemaphoreTake(ctx->snapshotMutex, pdMS_TO_TICKS(10)) == pdTRUE) {
        memcpy(ctx->sharedSnapshot, &localSnapshot, sizeof(SpectrumSnapshot));
        s_tea5767.getDiagnostics(s_tea_diag_cache);
        xSemaphoreGive(ctx->snapshotMutex);

        if (ctx->notifyTaskHandle != nullptr) {
            xTaskNotifyGive(ctx->notifyTaskHandle);
        }
    }
}

BaseType_t rf_scanner_start(SemaphoreHandle_t snapshotMutex, SpectrumSnapshot *sharedSnapshot, TaskHandle_t notifyTaskHandle) {
    s_rf_ctx.snapshotMutex = snapshotMutex;
    s_rf_ctx.sharedSnapshot = sharedSnapshot;
    s_rf_ctx.notifyTaskHandle = notifyTaskHandle;

    s_tea5767.init();
    s_tea5767.getDiagnostics(s_tea_diag_cache);
    WifiSniffer::init();
    BleScanner::init();

    return xTaskCreatePinnedToCore(
        Task_RF_Scanner,
        "GW_RF_Scanner",
        RF_TASK_STACK_SIZE,
        &s_rf_ctx,
        RF_TASK_PRIORITY,
        &s_rf_task_handle,
        RF_TASK_CORE
    );
}

void Task_RF_Scanner(void *param) {
    RFScannerContext *ctx = static_cast<RFScannerContext *>(param);
    static SpectrumSnapshot localSnapshot;
    uint16_t sequence = 0;

    while (true) {
        if (s_tune_pending) {
            s_tea5767.tune(s_req_tune_freq, false, false);
            s_tune_pending = false;
        }

        if (s_seek_pending) {
            float found = 0.0f;
            s_tea5767.seek(s_seek_direction, found);
            s_seek_pending = false;
        }

        if (s_mute_pending) {
            s_tea5767.setMute(s_req_mute);
            s_mute_pending = false;
        }

        if (s_mono_pending) {
            s_tea5767.setMono(s_req_mono);
            s_mono_pending = false;
        }

        if (s_dsp_pending) {
            s_tea5767.setDsp(s_req_soft_mute, s_req_hcc, s_req_snc);
            s_dsp_pending = false;
        }

        if (s_fm_band_pending) {
            s_tea5767.setBand(s_fm_band);
            s_fm_band_pending = false;
        }

        if (s_current_mode == OP_MODE_TUNER) {
            uint32_t tunerStartMs = millis();
            localSnapshot.seq = ++sequence;
            localSnapshot.timestampMs = tunerStartMs;
            localSnapshot.opMode = OP_MODE_TUNER;
            localSnapshot.tunerFreq = s_tea5767.getCurrentFrequency();

            FmReading r = s_tea5767.readCurrentStatus();
            localSnapshot.teaError = s_tea5767.getLastError();
            localSnapshot.tunerLevel = r.level;
            localSnapshot.tunerStereo = r.stereo;
            localSnapshot.tunerIfCount = r.ifCount;
            localSnapshot.tunerIfLock = r.validIf;
            localSnapshot.tunerMute = s_tea5767.isMuted();
            localSnapshot.tunerMono = s_tea5767.isMono();
            localSnapshot.sweepDurationMs = static_cast<uint16_t>(millis() - tunerStartMs);

            publishSnapshot(ctx, localSnapshot);

            // 500ms I2C polling interval avoids audible clicking on TEA5767 while staying responsive to commands
            for (int t = 0; t < 10 && s_current_mode == OP_MODE_TUNER &&
                 !s_tune_pending && !s_seek_pending && !s_mute_pending && !s_mono_pending && !s_dsp_pending; t++) {
                vTaskDelay(pdMS_TO_TICKS(50));
            }
            continue;
        }

        if (s_current_mode == OP_MODE_BUG_HUNTER) {
            uint32_t bugStartMs = millis();
            localSnapshot.seq = ++sequence;
            localSnapshot.timestampMs = bugStartMs;
            localSnapshot.opMode = OP_MODE_BUG_HUNTER;

            // 1. Fast sweep across active FM band
            localSnapshot.fmBand = s_tea5767.getBand();
            localSnapshot.fmBinCount = s_tea5767.getBinCount();
            localSnapshot.stationCount = 0;
            s_tea5767.sweep(localSnapshot.fmRssi, localSnapshot.stationList,
                            &localSnapshot.stationCount, MAX_DISCOVERED_STATIONS);
            localSnapshot.teaError = s_tea5767.getLastError();

            // 2. Measure dynamic ambient RF noise floor
            uint8_t minLev = 15;
            uint32_t sumLev = 0;
            const uint8_t bins = localSnapshot.fmBinCount;
            for (int i = 0; i < bins; i++) {
                uint8_t lev = localSnapshot.fmRssi[i];
                if (lev < minLev) minLev = lev;
                sumLev += lev;
            }
            uint8_t avgLev = (bins > 0) ? static_cast<uint8_t>(sumLev / bins) : 0;
            uint8_t noiseFloor = (minLev + avgLev) / 2;
            localSnapshot.bugNoiseFloor = noiseFloor;

            // 3. Isolate suspect bug transmitters:
            // - Analog bugs are strictly MONO (no 19 kHz pilot multiplexer)
            // - Near-field signal spike: level >= s_bug_sensitivity AND delta >= 3 above noise
            uint8_t bugCount = 0;
            uint8_t maxThreat = 0;

            for (uint8_t i = 0; i < localSnapshot.stationCount && bugCount < MAX_BUG_TARGETS; i++) {
                const FmStationRecord &st = localSnapshot.stationList[i];
                if (!st.stereo && st.level >= s_bug_sensitivity && st.level >= (noiseFloor + 3)) {
                    uint8_t delta = static_cast<uint8_t>(st.level - noiseFloor);
                    localSnapshot.bugList[bugCount].freqMHz = st.freqMHz;
                    localSnapshot.bugList[bugCount].level = st.level;
                    localSnapshot.bugList[bugCount].deltaAboveNoise = delta;
                    localSnapshot.bugList[bugCount].ifCount = st.ifCount;
                    localSnapshot.bugList[bugCount].validIf = st.validIf;
                    bugCount++;

                    if (st.level >= 11) {
                        maxThreat = 2; // Critical: Proximity transmitter detected!
                    } else if (maxThreat < 1) {
                        maxThreat = 1; // Suspicious carrier
                    }
                }
            }

            localSnapshot.bugCount = bugCount;
            localSnapshot.bugThreatLevel = maxThreat;
            localSnapshot.sweepDurationMs = static_cast<uint16_t>(millis() - bugStartMs);

            publishSnapshot(ctx, localSnapshot);

            vTaskDelay(pdMS_TO_TICKS(50));
            continue;
        }

        // --- SPECTRUM SWEEP MODE ---
        uint32_t sweepStartMs = millis();
        localSnapshot.seq = ++sequence;
        localSnapshot.timestampMs = sweepStartMs;
        localSnapshot.opMode = OP_MODE_SWEEP;

        // 1. FM BROADCAST SWEEP (EU 87.5-108.0 MHz or EXT 76.0-108.0 MHz on Wire1; skipped without STBY when paused)
        localSnapshot.fmBand = s_tea5767.getBand();
        localSnapshot.fmBinCount = s_tea5767.getBinCount();
        localSnapshot.stationCount = 0;
        if (s_fm_enabled) {
            s_tea5767.sweep(localSnapshot.fmRssi, localSnapshot.stationList,
                            &localSnapshot.stationCount, MAX_DISCOVERED_STATIONS);
            localSnapshot.teaError = s_tea5767.getLastError();
        } else {
            memset(localSnapshot.fmRssi, 0, sizeof(localSnapshot.fmRssi));
            localSnapshot.teaError = s_tea5767.getLastError();
        }

        // 2. WI-FI PROMISCUOUS CHANNEL HOPPING (Channels 1 - 13, or locked single channel)
        uint8_t lockCh = s_wifi_lock_channel;
        localSnapshot.wifiLockChannel = lockCh;
        localSnapshot.droneCount = 0;
        localSnapshot.protoCount = 0;
        WifiSniffer::sweepChannels(localSnapshot.wifiPkts, localSnapshot.wifiMaxRssi,
                                   localSnapshot.wifiNoiseFloor,
                                   localSnapshot.apList, localSnapshot.apCount,
                                   localSnapshot.clientList, localSnapshot.clientCount,
                                   localSnapshot.probeList, localSnapshot.probeCount,
                                   localSnapshot.wifiDeauthPkts, localSnapshot.wifiDeauthChannel,
                                   WIFI_CHANNEL_DWELL_MS, lockCh,
                                   localSnapshot.droneList, &localSnapshot.droneCount,
                                   localSnapshot.protoList, &localSnapshot.protoCount);

        // Guard delay between Wi-Fi promiscuous and BLE active scan on the shared 2.4 GHz RF transceiver
        vTaskDelay(pdMS_TO_TICKS(25));

        // 3. ACTIVE BLE SCAN WINDOW (NimBLE-Arduino) + merge BLE OpenDroneID detections
        DroneRecord bleDrones[MAX_DISCOVERED_DRONES];
        uint8_t bleDroneCount = 0;
        BleScanner::scan(BLE_SCAN_WINDOW_MS, localSnapshot.bleDevices, localSnapshot.bleMaxRssi,
                         localSnapshot.bleList, &localSnapshot.bleCount,
                         bleDrones, &bleDroneCount);
        for (uint8_t i = 0; i < bleDroneCount && localSnapshot.droneCount < MAX_DISCOVERED_DRONES; i++) {
            bool dup = false;
            for (uint8_t j = 0; j < localSnapshot.droneCount; j++) {
                if (memcmp(localSnapshot.droneList[j].mac, bleDrones[i].mac, 6) == 0) {
                    dup = true;
                    break;
                }
            }
            if (!dup) {
                localSnapshot.droneList[localSnapshot.droneCount++] = bleDrones[i];
            }
        }

        localSnapshot.sweepDurationMs = static_cast<uint16_t>(millis() - sweepStartMs);

        // 4. ATOMIC SNAPSHOT TRANSFER & CORE 0 NOTIFICATION
        publishSnapshot(ctx, localSnapshot);

        vTaskDelay(pdMS_TO_TICKS(s_fm_enabled ? 5 : 25));
    }
}
