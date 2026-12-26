#include <Arduino.h>
#include "config.h"
#include "types.h"
#include "rf/rf_scanner.h"
#include "telemetry/telemetry.h"

static SemaphoreHandle_t s_snapshot_mutex = nullptr;
static SpectrumSnapshot  s_shared_snapshot = {};
static TaskHandle_t      s_telemetry_task_handle = nullptr;
static TaskHandle_t      s_loop_task_handle = nullptr;
static volatile bool     s_sys_info_requested = false;

static void Task_Telemetry(void *param) {
    (void)param;
    static SpectrumSnapshot localSnapshot;
    uint16_t lastSentSeq = 0;
    bool hasSentSnapshot = false;

    while (true) {
        // Blocks indefinitely until Core 1 signals fresh telemetry or a SYS_INFO request
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);

        if (s_sys_info_requested) {
            s_sys_info_requested = false;
            SystemDiagContext sys = {};
            sys.rfTask = rf_scanner_get_task_handle();
            sys.telemTask = s_telemetry_task_handle;
            sys.loopTask = s_loop_task_handle;
            sys.opMode = static_cast<uint8_t>(rf_scanner_get_mode());
            sys.fmEnabled = rf_scanner_is_fm_enabled();
            sys.wifiLockCh = rf_scanner_get_wifi_lock();
            rf_scanner_get_tea_diag(sys.tea);
            Telemetry::streamSystemJson(Serial, sys);
        }

        if (xSemaphoreTake(s_snapshot_mutex, pdMS_TO_TICKS(10)) == pdTRUE) {
            if (!hasSentSnapshot || s_shared_snapshot.seq != lastSentSeq) {
                memcpy(&localSnapshot, &s_shared_snapshot, sizeof(SpectrumSnapshot));
                lastSentSeq = localSnapshot.seq;
                hasSentSnapshot = true;
                xSemaphoreGive(s_snapshot_mutex);

                Telemetry::streamJson(Serial, localSnapshot);
            } else {
                xSemaphoreGive(s_snapshot_mutex);
            }
        }
    }
}

void setup() {
    Serial.begin(SERIAL_BAUD_RATE);
    s_loop_task_handle = xTaskGetCurrentTaskHandle();

    s_snapshot_mutex = xSemaphoreCreateMutex();
    if (s_snapshot_mutex == nullptr) {
        Serial.println("{\"error\":\"Failed to create snapshot mutex\"}");
        return;
    }

    Serial.println("{\"status\":\"GhostWave Headless Online\",\"baud\":921600}");

    // Core 0: Telemetry task waits on notification from Core 1
    xTaskCreatePinnedToCore(
        Task_Telemetry,
        "GW_Telem",
        TELEMETRY_TASK_STACK_SIZE,
        nullptr,
        TELEMETRY_TASK_PRIORITY,
        &s_telemetry_task_handle,
        TELEMETRY_TASK_CORE
    );

    // Core 1: RF Scanner task performs sweeps and notifies Core 0
    rf_scanner_start(s_snapshot_mutex, &s_shared_snapshot, s_telemetry_task_handle);
}

static void handleSerialCommand(const char *cmd) {
    if (strncmp(cmd, "TUNE ", 5) == 0) {
        float f = atof(cmd + 5);
        float minF = (rf_scanner_get_fm_band() == FM_BAND_EXT) ? GHOSTWAVE_FM_EXT_START : GHOSTWAVE_FM_FREQ_START;
        float maxF = GHOSTWAVE_FM_FREQ_START + GHOSTWAVE_FM_FREQ_SPAN;
        if (f >= minF && f <= maxF) {
            rf_scanner_tune(f);
        }
    } else if (strcmp(cmd, "SWEEP") == 0) {
        rf_scanner_set_mode(OP_MODE_SWEEP);
    } else if (strncmp(cmd, "MUTE ", 5) == 0) {
        bool m = (cmd[5] == '1');
        rf_scanner_set_mute(m);
    } else if (strncmp(cmd, "MONO ", 5) == 0) {
        bool m = (cmd[5] == '1');
        rf_scanner_set_mono(m);
    } else if (strncmp(cmd, "FM_DSP ", 7) == 0 && strlen(cmd) >= 12) {
        bool sm  = (cmd[7]  == '1');
        bool hcc = (cmd[9]  == '1');
        bool snc = (cmd[11] == '1');
        rf_scanner_set_dsp(sm, hcc, snc);
    } else if (strncmp(cmd, "FM_SCAN ", 8) == 0) {
        rf_scanner_set_fm_enabled(cmd[8] == '1');
    } else if (strncmp(cmd, "FM_BAND ", 8) == 0) {
        bool ext = (strncmp(cmd + 8, "EXT", 3) == 0 || cmd[8] == '1');
        rf_scanner_set_fm_band(ext ? FM_BAND_EXT : FM_BAND_EU);
    } else if (strcmp(cmd, "SEEK_UP") == 0) {
        rf_scanner_seek(true);
    } else if (strcmp(cmd, "SEEK_DOWN") == 0) {
        rf_scanner_seek(false);
    } else if (strcmp(cmd, "BUG_HUNTER") == 0) {
        rf_scanner_set_mode(OP_MODE_BUG_HUNTER);
    } else if (strncmp(cmd, "BUG_SENS ", 9) == 0) {
        uint8_t s = static_cast<uint8_t>(atoi(cmd + 9));
        if (s >= 3 && s <= 15) {
            rf_scanner_set_bug_sensitivity(s);
        }
    } else if (strncmp(cmd, "WIFI_LOCK ", 10) == 0) {
        int ch = atoi(cmd + 10);
        if (ch >= 0 && ch <= GHOSTWAVE_WIFI_CHANNELS) {
            rf_scanner_set_wifi_lock(static_cast<uint8_t>(ch));
        }
    } else if (strcmp(cmd, "WIFI_UNLOCK") == 0) {
        rf_scanner_set_wifi_lock(0);
    } else if (strcmp(cmd, "SYS_INFO") == 0) {
        s_sys_info_requested = true;
        if (s_telemetry_task_handle != nullptr) {
            xTaskNotifyGive(s_telemetry_task_handle);
        }
    }
}

void loop() {
    static char cmdBuf[32];
    static size_t cmdLen = 0;

    while (Serial.available()) {
        char c = static_cast<char>(Serial.read());
        if (c == '\n' || c == '\r') {
            if (cmdLen > 0) {
                cmdBuf[cmdLen] = '\0';
                handleSerialCommand(cmdBuf);
                cmdLen = 0;
            }
        } else if (cmdLen < sizeof(cmdBuf) - 1) {
            cmdBuf[cmdLen++] = c;
        }
    }

    vTaskDelay(pdMS_TO_TICKS(20));
}
