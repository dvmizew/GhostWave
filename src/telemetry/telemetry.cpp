/**
 * @file telemetry.cpp
 * @brief Static JSON Serializer
 */

#include "telemetry/telemetry.h"
#include <Arduino.h>
#include <esp_app_desc.h>
#include <esp_chip_info.h>
#include <esp_efuse.h>
#include <esp_heap_caps.h>
#include <esp_mac.h>
#include <esp_ota_ops.h>
#include <esp_system.h>
#include <esp_timer.h>
#include <esp_wifi.h>
#include <nvs.h>
#include <stdio.h>
#include <string.h>

static char s_json_buffer[TELEMETRY_BUFFER_SIZE];

static const char *getAuthModeStr(uint8_t auth) {
    switch (auth) {
        case AUTH_WEP:  return "WEP";
        case AUTH_WPA:  return "WPA";
        case AUTH_WPA2: return "WPA2";
        case AUTH_WPA3: return "WPA3";
        case AUTH_OPEN:
        default:        return "OPEN";
    }
}

static void sanitizeJsonStr(const char *src, char *dst, size_t dstSize) {
    size_t s = 0;
    for (; s + 1 < dstSize && src[s] != '\0'; s++) {
        char c = src[s];
        dst[s] = (c >= 32 && c <= 126 && c != '"' && c != '\\') ? c : '.';
    }
    dst[s] = '\0';
}

size_t Telemetry::formatJson(const SpectrumSnapshot &snapshot, char *outBuffer, size_t maxLen) {
    if (outBuffer == nullptr || maxLen < 64) {
        return 0;
    }

    if (snapshot.opMode == OP_MODE_TUNER) {
        int written = snprintf(outBuffer, maxLen,
            "{\"node\":\"ghostwave\",\"mode\":\"tuner\",\"seq\":%u,\"freq\":%.1f,\"lev\":%u,\"stereo\":%s,\"if_cnt\":%u,\"if_lock\":%s,\"mute\":%s,\"mono\":%s}\n",
            snapshot.seq,
            snapshot.tunerFreq,
            snapshot.tunerLevel,
            snapshot.tunerStereo ? "true" : "false",
            snapshot.tunerIfCount,
            snapshot.tunerIfLock ? "true" : "false",
            snapshot.tunerMute ? "true" : "false",
            snapshot.tunerMono ? "true" : "false");
        return (written > 0 && static_cast<size_t>(written) < maxLen) ? static_cast<size_t>(written) : 0;
    }

    if (snapshot.opMode == OP_MODE_BUG_HUNTER) {
        int offset = snprintf(outBuffer, maxLen,
            "{\"node\":\"ghostwave\",\"mode\":\"bug_hunter\",\"seq\":%u,\"sweep_ms\":%u,\"noise\":%u,\"threat\":%u,\"targets\":[",
            snapshot.seq,
            snapshot.sweepDurationMs,
            snapshot.bugNoiseFloor,
            snapshot.bugThreatLevel);

        if (offset < 0 || static_cast<size_t>(offset) >= maxLen) {
            return 0;
        }

        for (uint8_t i = 0; i < snapshot.bugCount && i < MAX_BUG_TARGETS && offset < static_cast<int>(maxLen) - 80; i++) {
            const BugTargetRecord &b = snapshot.bugList[i];
            int written = snprintf(outBuffer + offset, maxLen - static_cast<size_t>(offset),
                "%s{\"freq\":%.1f,\"lev\":%u,\"delta\":%u,\"if_cnt\":%u,\"valid_if\":%s}",
                (i == 0) ? "" : ",",
                b.freqMHz,
                b.level,
                b.deltaAboveNoise,
                b.ifCount,
                b.validIf ? "true" : "false");
            if (written < 0 || static_cast<size_t>(offset + written) >= maxLen) {
                break;
            }
            offset += written;
        }

        if (offset <= static_cast<int>(maxLen) - 4) {
            int written = snprintf(outBuffer + offset, maxLen - static_cast<size_t>(offset), "]}\n");
            if (written > 0 && static_cast<size_t>(offset + written) < maxLen) {
                offset += written;
            }
        }

        return (offset > 0 && static_cast<size_t>(offset) < maxLen) ? static_cast<size_t>(offset) : 0;
    }

    const uint8_t fmBins = (snapshot.fmBinCount > 0 && snapshot.fmBinCount <= GHOSTWAVE_FM_MAX_BINS)
        ? snapshot.fmBinCount
        : GHOSTWAVE_FM_BINS;

    int offset = snprintf(outBuffer, maxLen,
        "{\"node\":\"ghostwave\",\"mode\":\"sweep\",\"seq\":%u,\"uptime_ms\":%lu,\"sweep_ms\":%u,\"tea_err\":%u,\"fm_band\":\"%s\",\"ble_devs\":%u,\"ble_rssi\":%d,\"deauth_pkts\":%u,\"deauth_ch\":%u,\"lock_ch\":%u,\"fm\":[",
        snapshot.seq, static_cast<unsigned long>(snapshot.timestampMs),
        snapshot.sweepDurationMs, snapshot.teaError,
        (snapshot.fmBand == FM_BAND_EXT) ? "ext" : "eu",
        snapshot.bleDevices, snapshot.bleMaxRssi,
        snapshot.wifiDeauthPkts, snapshot.wifiDeauthChannel, snapshot.wifiLockChannel);

    if (offset < 0 || static_cast<size_t>(offset) >= maxLen) {
        return 0;
    }

    // 1. FM Spectrum RSSI Bins (103 EU or 161 EXT values)
    for (int i = 0; i < fmBins && offset < static_cast<int>(maxLen) - 200; i++) {
        int written = snprintf(outBuffer + offset, maxLen - static_cast<size_t>(offset),
                               (i == 0) ? "%u" : ",%u", snapshot.fmRssi[i]);
        if (written < 0 || static_cast<size_t>(offset + written) >= maxLen) {
            break;
        }
        offset += written;
    }

    // 2. Wi-Fi Packet Counts (13 channels)
    if (offset < static_cast<int>(maxLen) - 180) {
        int written = snprintf(outBuffer + offset, maxLen - static_cast<size_t>(offset), "],\"wifi_pkts\":[");
        if (written > 0 && static_cast<size_t>(offset + written) < maxLen) {
            offset += written;
        }
    }

    for (int i = 0; i < GHOSTWAVE_WIFI_CHANNELS && offset < static_cast<int>(maxLen) - 150; i++) {
        int written = snprintf(outBuffer + offset, maxLen - static_cast<size_t>(offset),
                               (i == 0) ? "%u" : ",%u", snapshot.wifiPkts[i]);
        if (written < 0 || static_cast<size_t>(offset + written) >= maxLen) {
            break;
        }
        offset += written;
    }

    // 3. Wi-Fi Peak RSSI (13 channels)
    if (offset < static_cast<int>(maxLen) - 120) {
        int written = snprintf(outBuffer + offset, maxLen - static_cast<size_t>(offset), "],\"wifi_rssi\":[");
        if (written > 0 && static_cast<size_t>(offset + written) < maxLen) {
            offset += written;
        }
    }

    for (int i = 0; i < GHOSTWAVE_WIFI_CHANNELS && offset < static_cast<int>(maxLen) - 100; i++) {
        int written = snprintf(outBuffer + offset, maxLen - static_cast<size_t>(offset),
                               (i == 0) ? "%d" : ",%d", snapshot.wifiMaxRssi[i]);
        if (written < 0 || static_cast<size_t>(offset + written) >= maxLen) {
            break;
        }
        offset += written;
    }

    // 3b. Wi-Fi Hardware Noise Floor (13 channels)
    if (offset < static_cast<int>(maxLen) - 120) {
        int written = snprintf(outBuffer + offset, maxLen - static_cast<size_t>(offset), "],\"wifi_noise\":[");
        if (written > 0 && static_cast<size_t>(offset + written) < maxLen) {
            offset += written;
        }
    }

    for (int i = 0; i < GHOSTWAVE_WIFI_CHANNELS && offset < static_cast<int>(maxLen) - 100; i++) {
        int written = snprintf(outBuffer + offset, maxLen - static_cast<size_t>(offset),
                               (i == 0) ? "%d" : ",%d", snapshot.wifiNoiseFloor[i]);
        if (written < 0 || static_cast<size_t>(offset + written) >= maxLen) {
            break;
        }
        offset += written;
    }

    // 4. Discovered Wi-Fi APs
    if (offset < static_cast<int>(maxLen) - 80) {
        int written = snprintf(outBuffer + offset, maxLen - static_cast<size_t>(offset), "],\"aps\":[");
        if (written > 0 && static_cast<size_t>(offset + written) < maxLen) {
            offset += written;
        }
    }

    for (uint8_t i = 0; i < snapshot.apCount && i < MAX_DISCOVERED_APS && static_cast<size_t>(offset) + 272 < maxLen; i++) {
        const WifiApRecord &ap = snapshot.apList[i];
        char cleanSsid[33];
        char cleanWps[24];
        sanitizeJsonStr(ap.ssid, cleanSsid, sizeof(cleanSsid));
        sanitizeJsonStr(ap.wpsModel, cleanWps, sizeof(cleanWps));
        int written = snprintf(outBuffer + offset, maxLen - static_cast<size_t>(offset),
            "%s{\"ssid\":\"%s\",\"bssid\":\"%02x:%02x:%02x:%02x:%02x:%02x\",\"ch\":%u,\"rssi\":%d,\"auth\":\"%s\",\"sta\":%u,\"wifi\":%u,\"mlo\":%s,\"util\":%d,\"caps\":%u,\"mesh\":%u,\"mdid\":%u,\"cc\":\"%s\",\"txp\":%d,\"wps\":\"%s\"}",
            (i == 0) ? "" : ",",
            cleanSsid,
            ap.bssid[0], ap.bssid[1], ap.bssid[2], ap.bssid[3], ap.bssid[4], ap.bssid[5],
            ap.channel, ap.rssi, getAuthModeStr(ap.authMode), ap.staCount,
            ap.wifiStd,
            ap.mlo ? "true" : "false",
            (ap.channelUtil == 0xFF) ? -1 : static_cast<int>(ap.channelUtil),
            ap.caps,
            ap.mesh,
            ap.mdid,
            ap.country,
            ap.maxTxPower,
            cleanWps);
        if (written < 0 || static_cast<size_t>(offset + written) + 4 >= maxLen) {
            break;
        }
        offset += written;
    }

    // 5. Associated Wi-Fi Clients (Connected STAs only)
    if (static_cast<size_t>(offset) + 80 < maxLen) {
        int written = snprintf(outBuffer + offset, maxLen - static_cast<size_t>(offset), "],\"clients\":[");
        if (written > 0 && static_cast<size_t>(offset + written) + 4 < maxLen) {
            offset += written;
        }
    }

    for (uint8_t i = 0; i < snapshot.clientCount && i < MAX_DISCOVERED_CLIENTS && static_cast<size_t>(offset) + 210 < maxLen; i++) {
        const WifiClientRecord &cli = snapshot.clientList[i];
        int written = snprintf(outBuffer + offset, maxLen - static_cast<size_t>(offset),
            "%s{\"mac\":\"%02x:%02x:%02x:%02x:%02x:%02x\",\"bssid\":\"%02x:%02x:%02x:%02x:%02x:%02x\",\"ch\":%u,\"rssi\":%d,\"tx\":%u,\"rx\":%u,\"txb\":%lu,\"rxb\":%lu,\"rty\":%u,\"phy\":%u,\"mcs\":%u,\"rate\":%u,\"wifi\":%u,\"flg\":%u,\"eap\":%u}",
            (i == 0) ? "" : ",",
            cli.mac[0], cli.mac[1], cli.mac[2], cli.mac[3], cli.mac[4], cli.mac[5],
            cli.bssid[0], cli.bssid[1], cli.bssid[2], cli.bssid[3], cli.bssid[4], cli.bssid[5],
            cli.channel, cli.rssi,
            cli.txPkts, cli.rxPkts,
            static_cast<unsigned long>(cli.txBytes), static_cast<unsigned long>(cli.rxBytes),
            cli.retryPkts, cli.phyMode, cli.mcs, cli.maxRateMbps, cli.wifiStd, cli.flags, cli.eapolMask);
        if (written < 0 || static_cast<size_t>(offset + written) + 4 >= maxLen) {
            break;
        }
        offset += written;
    }

    // 5b. Directed Wi-Fi Probe Requests (strictly separate from associated clients)
    if (static_cast<size_t>(offset) + 60 < maxLen) {
        int written = snprintf(outBuffer + offset, maxLen - static_cast<size_t>(offset), "],\"probes\":[");
        if (written > 0 && static_cast<size_t>(offset + written) + 4 < maxLen) {
            offset += written;
        }
    }

    for (uint8_t i = 0; i < snapshot.probeCount && i < MAX_DISCOVERED_PROBES && static_cast<size_t>(offset) + 110 < maxLen; i++) {
        const WifiProbeRecord &pr = snapshot.probeList[i];
        char cleanSsid[33];
        sanitizeJsonStr(pr.ssid, cleanSsid, sizeof(cleanSsid));
        int written = snprintf(outBuffer + offset, maxLen - static_cast<size_t>(offset),
            "%s{\"mac\":\"%02x:%02x:%02x:%02x:%02x:%02x\",\"ssid\":\"%s\",\"rssi\":%d,\"ch\":%u}",
            (i == 0) ? "" : ",",
            pr.mac[0], pr.mac[1], pr.mac[2], pr.mac[3], pr.mac[4], pr.mac[5],
            cleanSsid, pr.rssi, pr.channel);
        if (written < 0 || static_cast<size_t>(offset + written) + 4 >= maxLen) {
            break;
        }
        offset += written;
    }

    // 6. Discovered BLE Devices
    if (static_cast<size_t>(offset) + 60 < maxLen) {
        int written = snprintf(outBuffer + offset, maxLen - static_cast<size_t>(offset), "],\"bles\":[");
        if (written > 0 && static_cast<size_t>(offset + written) + 4 < maxLen) {
            offset += written;
        }
    }

    for (uint8_t i = 0; i < snapshot.bleCount && i < MAX_DISCOVERED_BLE && static_cast<size_t>(offset) + 170 < maxLen; i++) {
        const BleDeviceRecord &ble = snapshot.bleList[i];
        char cleanName[24];
        sanitizeJsonStr(ble.name, cleanName, sizeof(cleanName));
        int written = snprintf(outBuffer + offset, maxLen - static_cast<size_t>(offset),
            "%s{\"name\":\"%s\",\"addr\":\"%02x:%02x:%02x:%02x:%02x:%02x\",\"at\":%u,\"rssi\":%d,\"txp\":%d,\"flg\":%u,\"cid\":%u,\"sub\":%u,\"svc\":%u,\"app\":%u}",
            (i == 0) ? "" : ",",
            cleanName,
            ble.addr[0], ble.addr[1], ble.addr[2], ble.addr[3], ble.addr[4], ble.addr[5],
            ble.addrType,
            ble.rssi,
            (ble.flags & BLE_FLAG_HAS_TXPOWER) ? static_cast<int>(ble.txPower) : 127,
            ble.flags,
            (ble.flags & BLE_FLAG_HAS_MFG) ? static_cast<unsigned>(ble.companyId) : 0U,
            (ble.flags & BLE_FLAG_HAS_MFG) ? static_cast<unsigned>(ble.mfgSubtype) : 0U,
            ble.serviceUuid,
            ble.appearance);
        if (written < 0 || static_cast<size_t>(offset + written) + 4 >= maxLen) {
            break;
        }
        offset += written;
    }

    // 7. Discovered Active FM Stations
    if (static_cast<size_t>(offset) + 60 < maxLen) {
        int written = snprintf(outBuffer + offset, maxLen - static_cast<size_t>(offset), "],\"stations\":[");
        if (written > 0 && static_cast<size_t>(offset + written) + 4 < maxLen) {
            offset += written;
        }
    }

    for (uint8_t i = 0; i < snapshot.stationCount && i < MAX_DISCOVERED_STATIONS && static_cast<size_t>(offset) + 80 < maxLen; i++) {
        const FmStationRecord &st = snapshot.stationList[i];
        int written = snprintf(outBuffer + offset, maxLen - static_cast<size_t>(offset),
            "%s{\"freq\":%.1f,\"lev\":%u,\"stereo\":%s,\"if_cnt\":%u,\"if_lock\":%s}",
            (i == 0) ? "" : ",",
            st.freqMHz,
            st.level,
            st.stereo ? "true" : "false",
            st.ifCount,
            st.validIf ? "true" : "false");
        if (written < 0 || static_cast<size_t>(offset + written) + 4 >= maxLen) {
            break;
        }
        offset += written;
    }

    // 8. OpenDroneID / ASTM F3411 Drones (Wi-Fi Beacon + NAN + BLE)
    if (static_cast<size_t>(offset) + 32 < maxLen) {
        int written = snprintf(outBuffer + offset, maxLen - static_cast<size_t>(offset), "],\"drones\":[");
        if (written > 0 && static_cast<size_t>(offset + written) + 4 < maxLen) {
            offset += written;
        }
    }

    for (uint8_t i = 0; i < snapshot.droneCount && i < MAX_DISCOVERED_DRONES && static_cast<size_t>(offset) + 210 < maxLen; i++) {
        const DroneRecord &dr = snapshot.droneList[i];
        char cleanId[21];
        sanitizeJsonStr(dr.uasId, cleanId, sizeof(cleanId));
        const char *trStr = (dr.transport == DRONE_TR_WIFI_NAN) ? "WiFi-NAN" : ((dr.transport == DRONE_TR_BLE) ? "BLE" : "WiFi-Bcn");
        int written = snprintf(outBuffer + offset, maxLen - static_cast<size_t>(offset),
            "%s{\"mac\":\"%02x:%02x:%02x:%02x:%02x:%02x\",\"id\":\"%s\",\"ua\":%u,\"tr\":\"%s\",\"rssi\":%d,\"ch\":%u,\"lat\":%ld,\"lon\":%ld,\"alt\":%d,\"spd\":%u,\"olat\":%ld,\"olon\":%ld,\"st\":%u}",
            (i == 0) ? "" : ",",
            dr.mac[0], dr.mac[1], dr.mac[2], dr.mac[3], dr.mac[4], dr.mac[5],
            cleanId, dr.uaType, trStr, dr.rssi, dr.channel,
            static_cast<long>(dr.lat), static_cast<long>(dr.lon),
            static_cast<int>(dr.altM), static_cast<unsigned>(dr.speedCmS),
            static_cast<long>(dr.opLat), static_cast<long>(dr.opLon),
            static_cast<unsigned>(dr.status));
        if (written < 0 || static_cast<size_t>(offset + written) + 4 >= maxLen) {
            break;
        }
        offset += written;
    }

    // 9. 802.11 P2P & Vendor Protocols (ESP-NOW, Apple AWDL, Wi-Fi Direct, Miracast WFD)
    if (static_cast<size_t>(offset) + 32 < maxLen) {
        int written = snprintf(outBuffer + offset, maxLen - static_cast<size_t>(offset), "],\"protos\":[");
        if (written > 0 && static_cast<size_t>(offset + written) + 4 < maxLen) {
            offset += written;
        }
    }

    for (uint8_t i = 0; i < snapshot.protoCount && i < MAX_DISCOVERED_PROTOS && static_cast<size_t>(offset) + 90 < maxLen; i++) {
        const WifiProtoRecord &pr = snapshot.protoList[i];
        const char *pStr = (pr.proto == PROTO_ESPNOW) ? "ESP-NOW" :
                           (pr.proto == PROTO_AWDL)   ? "AWDL" :
                           (pr.proto == PROTO_WFD)    ? "WFD" : "P2P";
        int written = snprintf(outBuffer + offset, maxLen - static_cast<size_t>(offset),
            "%s{\"mac\":\"%02x:%02x:%02x:%02x:%02x:%02x\",\"p\":\"%s\",\"ch\":%u,\"rssi\":%d,\"pkts\":%u}",
            (i == 0) ? "" : ",",
            pr.mac[0], pr.mac[1], pr.mac[2], pr.mac[3], pr.mac[4], pr.mac[5],
            pStr, pr.channel, pr.rssi, static_cast<unsigned>(pr.pkts));
        if (written < 0 || static_cast<size_t>(offset + written) + 4 >= maxLen) {
            break;
        }
        offset += written;
    }

    if (static_cast<size_t>(offset) + 4 <= maxLen) {
        int written = snprintf(outBuffer + offset, maxLen - static_cast<size_t>(offset), "]}\n");
        if (written > 0 && static_cast<size_t>(offset + written) < maxLen) {
            return static_cast<size_t>(offset + written);
        }
    }

    return 0;
}

size_t Telemetry::streamJson(Print &output, const SpectrumSnapshot &snapshot) {
    size_t len = formatJson(snapshot, s_json_buffer, sizeof(s_json_buffer));
    if (len > 0) {
        output.write(reinterpret_cast<const uint8_t *>(s_json_buffer), len);
    }
    return len;
}

static const char *getResetReasonStr(esp_reset_reason_t r) {
    switch (r) {
        case ESP_RST_POWERON:   return "POWERON";
        case ESP_RST_EXT:       return "EXT";
        case ESP_RST_SW:        return "SW";
        case ESP_RST_PANIC:     return "PANIC";
        case ESP_RST_INT_WDT:   return "INT_WDT";
        case ESP_RST_TASK_WDT:  return "TASK_WDT";
        case ESP_RST_WDT:       return "WDT";
        case ESP_RST_DEEPSLEEP: return "DEEPSLEEP";
        case ESP_RST_BROWNOUT:  return "BROWNOUT";
        case ESP_RST_SDIO:      return "SDIO";
        case ESP_RST_USB:       return "USB";
        case ESP_RST_JTAG:      return "JTAG";
        case ESP_RST_EFUSE:     return "EFUSE";
        case ESP_RST_PWR_GLITCH:return "PWR_GLITCH";
        case ESP_RST_CPU_LOCKUP:return "CPU_LOCKUP";
        case ESP_RST_UNKNOWN:
        default:                return "UNKNOWN";
    }
}

static const char *getFlashModeStr(FlashMode_t m) {
    switch (m) {
        case FM_QIO:       return "QIO";
        case FM_QOUT:      return "QOUT";
        case FM_DIO:       return "DIO";
        case FM_DOUT:      return "DOUT";
        case FM_FAST_READ: return "FAST_READ";
        case FM_SLOW_READ: return "SLOW_READ";
        default:           return "UNKNOWN";
    }
}

static const char *getOpModeStr(uint8_t mode) {
    switch (mode) {
        case OP_MODE_TUNER:      return "tuner";
        case OP_MODE_BUG_HUNTER: return "bug_hunter";
        case OP_MODE_SWEEP:
        default:                 return "sweep";
    }
}

static void formatMacStr(const uint8_t mac[6], char out[18]) {
    snprintf(out, 18, "%02x:%02x:%02x:%02x:%02x:%02x",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
}

size_t Telemetry::formatSystemJson(const SystemDiagContext &ctx, char *outBuffer, size_t maxLen) {
    if (outBuffer == nullptr || maxLen < 256) {
        return 0;
    }

    // Cache slow / immutable hardware & partition metadata once (ESP.getSketchSize verifies flash)
    static bool     s_cached = false;
    static char     s_model[32] = "";
    static uint16_t s_rev = 0;
    static uint8_t  s_cores = 0;
    static uint32_t s_features = 0;
    static uint32_t s_pkgVer = 0;
    static char     s_macSta[18] = "--";
    static char     s_macAp[18]  = "--";
    static char     s_macBt[18]  = "--";
    static char     s_macEth[18] = "--";
    static uint32_t s_flashSize = 0;
    static uint32_t s_flashSpeed = 0;
    static uint32_t s_flashFreqMhz = 0;
    static const char *s_flashMode = "UNKNOWN";
    static uint32_t s_sketchSize = 0;
    static char     s_partLabel[17] = "--";
    static uint32_t s_partAddr = 0;
    static uint32_t s_partSize = 0;
    static bool     s_partEnc = false;
    static char     s_elfSha[17] = "";
    static char     s_buildDate[24] = "";
    static char     s_buildTime[16] = "";
    static const char *s_idfVer = "";
    static const char *s_coreVer = "";
    static const char *s_resetReason = "UNKNOWN";
    static uint32_t s_heapTotal = 0;
    static uint32_t s_psramTotal = 0;

    if (!s_cached) {
        esp_chip_info_t ci = {};
        esp_chip_info(&ci);
        sanitizeJsonStr(ESP.getChipModel(), s_model, sizeof(s_model));
        s_rev = ESP.getChipRevision();
        s_cores = ci.cores;
        s_features = ci.features;
        s_pkgVer = esp_efuse_get_pkg_ver();

        uint8_t mac[6];
        if (esp_read_mac(mac, ESP_MAC_WIFI_STA) == ESP_OK)    formatMacStr(mac, s_macSta);
        if (esp_read_mac(mac, ESP_MAC_WIFI_SOFTAP) == ESP_OK) formatMacStr(mac, s_macAp);
        if (esp_read_mac(mac, ESP_MAC_BT) == ESP_OK)          formatMacStr(mac, s_macBt);
        if (esp_read_mac(mac, ESP_MAC_ETH) == ESP_OK)         formatMacStr(mac, s_macEth);

        s_flashSize = ESP.getFlashChipSize();
        s_flashSpeed = ESP.getFlashChipSpeed();
        s_flashFreqMhz = ESP.getFlashFrequencyMHz();
        s_flashMode = getFlashModeStr(ESP.getFlashChipMode());
        s_sketchSize = ESP.getSketchSize();

        const esp_partition_t *part = esp_ota_get_running_partition();
        if (part != nullptr) {
            sanitizeJsonStr(part->label, s_partLabel, sizeof(s_partLabel));
            s_partAddr = part->address;
            s_partSize = part->size;
            s_partEnc = part->encrypted;
        }

        const esp_app_desc_t *desc = esp_app_get_description();
        if (desc != nullptr) {
            snprintf(s_elfSha, sizeof(s_elfSha), "%02x%02x%02x%02x%02x%02x%02x%02x",
                     desc->app_elf_sha256[0], desc->app_elf_sha256[1],
                     desc->app_elf_sha256[2], desc->app_elf_sha256[3],
                     desc->app_elf_sha256[4], desc->app_elf_sha256[5],
                     desc->app_elf_sha256[6], desc->app_elf_sha256[7]);
        }
        sanitizeJsonStr(__DATE__, s_buildDate, sizeof(s_buildDate));
        sanitizeJsonStr(__TIME__, s_buildTime, sizeof(s_buildTime));

        s_idfVer = ESP.getSdkVersion();
        s_coreVer = ESP.getCoreVersion();
        s_resetReason = getResetReasonStr(esp_reset_reason());
        s_heapTotal = ESP.getHeapSize();
        s_psramTotal = ESP.getPsramSize();
        s_cached = true;
    }

    // Dynamic metrics (fast, non-blocking, zero heap allocation)
    const uint64_t uptimeMs = static_cast<uint64_t>(esp_timer_get_time() / 1000LL);
    const uint32_t cpuMhz   = ESP.getCpuFreqMHz();
    const uint32_t xtalMhz  = getXtalFrequencyMhz();
    const uint32_t apbHz    = getApbFrequency();

    const uint32_t heapFree   = ESP.getFreeHeap();
    const uint32_t heapMin    = ESP.getMinFreeHeap();
    const uint32_t heapMaxBlk = ESP.getMaxAllocHeap();
    const uint32_t dramFree   = static_cast<uint32_t>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    const uint32_t dramMaxBlk = static_cast<uint32_t>(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    const uint32_t psramFree  = ESP.getFreePsram();

    nvs_stats_t nvs = {};
    const bool nvsOk = (nvs_get_stats(nullptr, &nvs) == ESP_OK);

    const uint32_t taskCount = static_cast<uint32_t>(uxTaskGetNumberOfTasks());
    const uint32_t rfHwm    = (ctx.rfTask != nullptr) ? static_cast<uint32_t>(uxTaskGetStackHighWaterMark(ctx.rfTask)) : 0U;
    const uint32_t telemHwm = (ctx.telemTask != nullptr) ? static_cast<uint32_t>(uxTaskGetStackHighWaterMark(ctx.telemTask)) : 0U;
    const uint32_t loopHwm  = (ctx.loopTask != nullptr) ? static_cast<uint32_t>(uxTaskGetStackHighWaterMark(ctx.loopTask)) : 0U;
#ifdef CONFIG_ARDUINO_LOOP_STACK_SIZE
    const uint32_t loopTotal = CONFIG_ARDUINO_LOOP_STACK_SIZE;
#else
    const uint32_t loopTotal = 8192U;
#endif

    int8_t txPwrQ = 0;
    const bool hasTxPwr = (esp_wifi_get_max_tx_power(&txPwrQ) == ESP_OK);
    uint8_t wifiCh = 0;
    wifi_second_chan_t wifiSec = WIFI_SECOND_CHAN_NONE;
    const bool hasWifiCh = (esp_wifi_get_channel(&wifiCh, &wifiSec) == ESP_OK);
    char wifiCc[4] = {0};
    const bool hasWifiCc = (esp_wifi_get_country_code(wifiCc) == ESP_OK);
    char cleanWifiCc[4] = "--";
    if (hasWifiCc && wifiCc[0] != '\0') {
        sanitizeJsonStr(wifiCc, cleanWifiCc, sizeof(cleanWifiCc));
    }

    const uint32_t partFree = (s_partSize > s_sketchSize) ? (s_partSize - s_sketchSize) : 0U;

    char txHex[11] = "";
    char rxHex[11] = "";
    if (ctx.tea.hasTx) {
        snprintf(txHex, sizeof(txHex), "%02x%02x%02x%02x%02x",
                 ctx.tea.lastTx[0], ctx.tea.lastTx[1], ctx.tea.lastTx[2], ctx.tea.lastTx[3], ctx.tea.lastTx[4]);
    }
    if (ctx.tea.hasRx) {
        snprintf(rxHex, sizeof(rxHex), "%02x%02x%02x%02x%02x",
                 ctx.tea.lastRx[0], ctx.tea.lastRx[1], ctx.tea.lastRx[2], ctx.tea.lastRx[3], ctx.tea.lastRx[4]);
    }

    int written = snprintf(outBuffer, maxLen,
        "{\"node\":\"ghostwave\",\"mode\":\"sys\",\"uptime_ms\":%llu,"
        "\"chip\":{\"model\":\"%s\",\"rev_maj\":%u,\"rev_min\":%u,\"cores\":%u,\"pkg\":%lu,\"features\":%lu,"
        "\"cpu_mhz\":%lu,\"xtal_mhz\":%lu,\"apb_hz\":%lu,\"reset\":\"%s\","
        "\"idf\":\"%s\",\"core\":\"%s\",\"sha\":\"%s\",\"build\":\"%s %s\","
        "\"mac_sta\":\"%s\",\"mac_ap\":\"%s\",\"mac_bt\":\"%s\",\"mac_eth\":\"%s\"},"
        "\"mem\":{\"heap_tot\":%lu,\"heap_free\":%lu,\"heap_min\":%lu,\"heap_max\":%lu,"
        "\"dram_free\":%lu,\"dram_max\":%lu,\"psram_tot\":%lu,\"psram_free\":%lu},"
        "\"flash\":{\"size\":%lu,\"speed\":%lu,\"freq_mhz\":%lu,\"mode\":\"%s\","
        "\"sketch\":%lu,\"part_label\":\"%s\",\"part_addr\":%lu,\"part_size\":%lu,\"part_free\":%lu,\"part_enc\":%s,"
        "\"nvs_ok\":%s,\"nvs_used\":%u,\"nvs_free\":%u,\"nvs_tot\":%u,\"nvs_ns\":%u},"
        "\"rtos\":{\"tasks\":%lu,\"stacks\":["
        "{\"name\":\"GW_RF_Scanner\",\"core\":%u,\"prio\":%u,\"tot\":%u,\"hwm\":%lu},"
        "{\"name\":\"GW_Telem\",\"core\":%u,\"prio\":%u,\"tot\":%u,\"hwm\":%lu},"
        "{\"name\":\"loopTask\",\"core\":1,\"prio\":1,\"tot\":%lu,\"hwm\":%lu}]},"
        "\"rf\":{\"op\":\"%s\",\"fm_scan\":%s,\"wifi_lock\":%u,\"wifi_ch\":%u,\"wifi_tx_qdbm\":%d,\"wifi_cc\":\"%s\","
        "\"baud\":%lu,\"buf\":%u},"
        "\"tea\":{\"addr\":%u,\"sda\":%u,\"scl\":%u,\"clk\":%lu,\"init\":%s,\"online\":%s,\"err\":%u,"
        "\"tx_err\":%u,\"rx_err\":%u,\"recov\":%u,\"tx\":\"%s\",\"rx\":\"%s\"}}\n",
        static_cast<unsigned long long>(uptimeMs),
        s_model, static_cast<unsigned>(s_rev / 100U), static_cast<unsigned>(s_rev % 100U),
        static_cast<unsigned>(s_cores), static_cast<unsigned long>(s_pkgVer), static_cast<unsigned long>(s_features),
        static_cast<unsigned long>(cpuMhz), static_cast<unsigned long>(xtalMhz), static_cast<unsigned long>(apbHz),
        s_resetReason, s_idfVer, s_coreVer, s_elfSha, s_buildDate, s_buildTime,
        s_macSta, s_macAp, s_macBt, s_macEth,
        static_cast<unsigned long>(s_heapTotal), static_cast<unsigned long>(heapFree),
        static_cast<unsigned long>(heapMin), static_cast<unsigned long>(heapMaxBlk),
        static_cast<unsigned long>(dramFree), static_cast<unsigned long>(dramMaxBlk),
        static_cast<unsigned long>(s_psramTotal), static_cast<unsigned long>(psramFree),
        static_cast<unsigned long>(s_flashSize), static_cast<unsigned long>(s_flashSpeed),
        static_cast<unsigned long>(s_flashFreqMhz), s_flashMode,
        static_cast<unsigned long>(s_sketchSize), s_partLabel,
        static_cast<unsigned long>(s_partAddr), static_cast<unsigned long>(s_partSize),
        static_cast<unsigned long>(partFree), s_partEnc ? "true" : "false",
        nvsOk ? "true" : "false",
        static_cast<unsigned>(nvs.used_entries), static_cast<unsigned>(nvs.free_entries),
        static_cast<unsigned>(nvs.total_entries), static_cast<unsigned>(nvs.namespace_count),
        static_cast<unsigned long>(taskCount),
        static_cast<unsigned>(RF_TASK_CORE), static_cast<unsigned>(RF_TASK_PRIORITY),
        static_cast<unsigned>(RF_TASK_STACK_SIZE), static_cast<unsigned long>(rfHwm),
        static_cast<unsigned>(TELEMETRY_TASK_CORE), static_cast<unsigned>(TELEMETRY_TASK_PRIORITY),
        static_cast<unsigned>(TELEMETRY_TASK_STACK_SIZE), static_cast<unsigned long>(telemHwm),
        static_cast<unsigned long>(loopTotal), static_cast<unsigned long>(loopHwm),
        getOpModeStr(ctx.opMode), ctx.fmEnabled ? "true" : "false",
        static_cast<unsigned>(ctx.wifiLockCh),
        hasWifiCh ? static_cast<unsigned>(wifiCh) : 0U,
        hasTxPwr ? static_cast<int>(txPwrQ) : -1,
        cleanWifiCc,
        static_cast<unsigned long>(SERIAL_BAUD_RATE), static_cast<unsigned>(TELEMETRY_BUFFER_SIZE),
        static_cast<unsigned>(ctx.tea.i2cAddr), static_cast<unsigned>(ctx.tea.sdaPin),
        static_cast<unsigned>(ctx.tea.sclPin), static_cast<unsigned long>(ctx.tea.clockHz),
        ctx.tea.initialized ? "true" : "false", ctx.tea.online ? "true" : "false",
        static_cast<unsigned>(ctx.tea.lastError),
        static_cast<unsigned>(ctx.tea.txErrors), static_cast<unsigned>(ctx.tea.rxErrors),
        static_cast<unsigned>(ctx.tea.busRecoveries),
        txHex, rxHex);

    return (written > 0 && static_cast<size_t>(written) < maxLen) ? static_cast<size_t>(written) : 0;
}

size_t Telemetry::streamSystemJson(Print &output, const SystemDiagContext &ctx) {
    size_t len = formatSystemJson(ctx, s_json_buffer, sizeof(s_json_buffer));
    if (len > 0) {
        output.write(reinterpret_cast<const uint8_t *>(s_json_buffer), len);
    }
    return len;
}
