#ifndef GHOSTWAVE_RF_ODID_PARSER_H
#define GHOSTWAVE_RF_ODID_PARSER_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "types.h"

static inline uint16_t odidReadU16Le(const uint8_t *p) {
    return static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8);
}

static inline int32_t odidReadI32Le(const uint8_t *p) {
    uint32_t u = static_cast<uint32_t>(p[0]) |
                 (static_cast<uint32_t>(p[1]) << 8) |
                 (static_cast<uint32_t>(p[2]) << 16) |
                 (static_cast<uint32_t>(p[3]) << 24);
    return static_cast<int32_t>(u);
}

// Parse a single 25-byte ASTM F3411 / OpenDroneID message into an existing DroneRecord (merging fields)
static inline bool odidParseSingleMsg(const uint8_t *msg, size_t len, DroneRecord &rec) {
    if (msg == nullptr || len < 25) return false;
    const uint8_t msgType = static_cast<uint8_t>((msg[0] >> 4) & 0x0F);

    if (msgType == 0x0) { // Basic ID
        rec.uaType = static_cast<uint8_t>(msg[1] & 0x0F);
        size_t outLen = 0;
        for (size_t i = 0; i < 20 && msg[2 + i] != 0; i++) {
            char c = static_cast<char>(msg[2 + i]);
            rec.uasId[outLen++] = (c >= 32 && c <= 126) ? c : '.';
        }
        rec.uasId[outLen] = '\0';
        return true;
    }

    if (msgType == 0x1) { // Location / Vector
        rec.status = static_cast<uint8_t>((msg[1] >> 4) & 0x0F);
        const bool speedMult = (msg[1] & 0x01) != 0;
        const uint8_t rawSpd = msg[3];
        if (speedMult && rawSpd == 255) {
            rec.speedCmS = 0xFFFF;
        } else {
            uint32_t cmS = speedMult
                ? (static_cast<uint32_t>(rawSpd) * 75U + 6375U)
                : (static_cast<uint32_t>(rawSpd) * 25U);
            rec.speedCmS = (cmS > 65534U) ? 65534U : static_cast<uint16_t>(cmS);
        }

        const int32_t lat = odidReadI32Le(&msg[5]);
        const int32_t lon = odidReadI32Le(&msg[9]);
        if (lat != 0 || lon != 0) {
            rec.lat = lat;
            rec.lon = lon;
        }

        // Prefer Geodetic altitude (bytes 15..16), fallback to Barometric (bytes 13..14)
        uint16_t rawAlt = odidReadU16Le(&msg[15]);
        if (rawAlt == 0) rawAlt = odidReadU16Le(&msg[13]);
        if (rawAlt != 0) {
            int32_t altM = static_cast<int32_t>(rawAlt / 2U) - 1000;
            rec.altM = static_cast<int16_t>(altM);
        }
        return true;
    }

    if (msgType == 0x4) { // System (Operator location)
        const int32_t opLat = odidReadI32Le(&msg[2]);
        const int32_t opLon = odidReadI32Le(&msg[6]);
        if (opLat != 0 || opLon != 0) {
            rec.opLat = opLat;
            rec.opLon = opLon;
        }
        return true;
    }

    if (msgType == 0x5 && rec.uasId[0] == '\0') { // Operator ID fallback when Basic ID not yet seen
        size_t outLen = 0;
        for (size_t i = 0; i < 20 && msg[2 + i] != 0; i++) {
            char c = static_cast<char>(msg[2 + i]);
            rec.uasId[outLen++] = (c >= 32 && c <= 126) ? c : '.';
        }
        rec.uasId[outLen] = '\0';
        return true;
    }

    return (msgType <= 0x5);
}

// Parse either a single 25-byte ODID message or a 0xF Message Pack
static inline bool odidParsePayload(const uint8_t *payload, size_t len, DroneRecord &rec) {
    if (payload == nullptr || len < 25) return false;
    const uint8_t msgType = static_cast<uint8_t>((payload[0] >> 4) & 0x0F);
    if (msgType == 0xF) { // Message Pack
        const uint8_t singleSize = payload[1];
        const uint8_t count = payload[2];
        if (singleSize != 25 || count == 0 || count > 9) return false;
        bool parsedAny = false;
        for (uint8_t i = 0; i < count; i++) {
            size_t off = 3U + static_cast<size_t>(i) * 25U;
            if (off + 25U > len) break;
            if (odidParseSingleMsg(&payload[off], 25U, rec)) {
                parsedAny = true;
            }
        }
        return parsedAny;
    }
    return odidParseSingleMsg(payload, len, rec);
}

static inline void odidInitRecord(DroneRecord &rec, const uint8_t mac[6], uint8_t transport, uint8_t channel, int8_t rssi) {
    memset(&rec, 0, sizeof(rec));
    memcpy(rec.mac, mac, 6);
    rec.altM = -1000;
    rec.speedCmS = 0xFFFF;
    rec.transport = transport;
    rec.channel = channel;
    rec.rssi = rssi;
}

#endif // GHOSTWAVE_RF_ODID_PARSER_H
