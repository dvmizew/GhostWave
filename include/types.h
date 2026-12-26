#ifndef GHOSTWAVE_TYPES_H
#define GHOSTWAVE_TYPES_H

#include <stdint.h>
#include "config.h"

#define MAX_DISCOVERED_APS      16
#define MAX_DISCOVERED_BLE      12
#define MAX_DISCOVERED_STATIONS 8

enum WifiAuthMode : uint8_t {
    AUTH_OPEN = 0,
    AUTH_WEP  = 1,
    AUTH_WPA  = 2,
    AUTH_WPA2 = 3,
    AUTH_WPA3 = 4
};

enum SystemOpMode : uint8_t {
    OP_MODE_SWEEP      = 0,
    OP_MODE_TUNER      = 1,
    OP_MODE_BUG_HUNTER = 2
};

#define MAX_BUG_TARGETS 4

struct BugTargetRecord {
    float   freqMHz;
    uint8_t level;
    uint8_t deltaAboveNoise;
    uint8_t ifCount;
    bool    validIf;
};

struct FmStationRecord {
    float   freqMHz;
    uint8_t level;
    uint8_t ifCount;
    bool    stereo;
    bool    validIf;
};

// Bitmask flags for WifiApRecord::caps
#define WIFI_AP_CAP_40MHZ     0x01  // 40 MHz HT Operation active
#define WIFI_AP_CAP_PMF_CAP   0x02  // 802.11w PMF Capable (RSN MFPC)
#define WIFI_AP_CAP_PMF_REQ   0x04  // 802.11w PMF Required (RSN MFPR)
#define WIFI_AP_CAP_WPS       0x08  // WPS enabled (Vendor IE 00:50:F2:04)
#define WIFI_AP_CAP_WPS_LOCK  0x10  // WPS AP Setup Locked (0x1057 == 1)
#define WIFI_AP_CAP_11K       0x20  // 802.11k RRM Enabled Capabilities (IE 70)
#define WIFI_AP_CAP_11V       0x40  // 802.11v BSS Transition (IE 127 bit 19)
#define WIFI_AP_CAP_11R       0x80  // 802.11r Fast Transition (IE 54)

// Bitmask flags for WifiApRecord::mesh
#define WIFI_AP_MESH_EASYMESH  0x01  // Wi-Fi Alliance Multi-AP / EasyMesh (50:6F:9A:1B)
#define WIFI_AP_MESH_FRONTHAUL 0x02  // EasyMesh Fronthaul BSS (subelem 0x06 bit 5)
#define WIFI_AP_MESH_BACKHAUL  0x04  // EasyMesh Backhaul BSS (subelem 0x06 bit 6)
#define WIFI_AP_MESH_BSTA      0x08  // EasyMesh Backhaul STA (subelem 0x06 bit 7)
#define WIFI_AP_MESH_11S       0x10  // IEEE 802.11s Native Mesh (IE 113 / 114)

struct WifiApRecord {
    char     ssid[33];                                       // Up to 32 characters + null terminator (IEEE 802.11 standard)
    uint8_t  bssid[6];
    uint8_t  channel;
    int8_t   rssi;
    uint8_t  authMode;                                       // WifiAuthMode (0=Open, 1=WEP, 2=WPA, 3=WPA2, 4=WPA3)
    uint16_t staCount;                                       // QBSS BSS Load client station count (if reported by AP)
    uint8_t  wifiStd;                                        // Generation: 1=Legacy b/g, 4=Wi-Fi 4, 5=Wi-Fi 5, 6=Wi-Fi 6, 7=Wi-Fi 7
    bool     mlo;                                            // Multi-Link Operation (MLO) flag
    uint8_t  channelUtil;                                    // QBSS Load Channel Utilization 0..100% (0xFF = not advertised)
    uint8_t  caps;                                           // Bitmask of WIFI_AP_CAP_*
    uint8_t  mesh;                                           // Bitmask of WIFI_AP_MESH_*
    uint16_t mdid;                                           // IEEE 802.11r Mobility Domain ID (0 = absent)
    char     country[3];                                     // 2-char ISO country code (empty if absent)
    int8_t   maxTxPower;                                     // Country IE max TX power in dBm (0 = unknown)
    char     wpsModel[24];                                   // WPS Model/Device/Manufacturer string (empty if absent)
};

// Bitmask flags for WifiClientRecord::flags
#define WIFI_CLI_FLAG_ENCRYPTED   0x01  // Protected (WPA/WPA2/WPA3) data frame seen
#define WIFI_CLI_FLAG_QOS         0x02  // QoS / WMM Data frame seen
#define WIFI_CLI_FLAG_PWRSAVE     0x04  // Client currently in 802.11 Power Save (Sleep)
#define WIFI_CLI_FLAG_TX_RSSI     0x08  // RSSI measured directly from Client TX (ToDS=1)
#define WIFI_CLI_FLAG_40MHZ       0x10  // 40 MHz channel bandwidth observed or advertised
#define WIFI_CLI_FLAG_SGI         0x20  // Short Guard Interval observed or advertised
#define WIFI_CLI_FLAG_RANDOM_MAC  0x40  // Locally Administered (Randomized / Private) MAC

struct WifiClientRecord {
    uint8_t  mac[6];                                        // Client STA MAC
    uint8_t  bssid[6];                                      // Associated AP BSSID (always non-zero)
    uint8_t  channel;
    int8_t   rssi;                                          // True Client TX RSSI (-128 until TX_RSSI seen)
    uint8_t  wifiStd;                                       // Observed client Wi-Fi gen (0=unknown, 4=n, 5=ac, 6=ax, 7=be)
    uint8_t  phyMode;                                       // rx_ctrl.sig_mode (0=11b/g, 1=HT/11n)
    uint8_t  mcs;                                           // HT MCS index 0..7 (valid when phyMode==1)
    uint8_t  maxRateMbps;                                   // Peak observed client TX PHY rate in Mbps (0=unknown)
    uint8_t  flags;                                         // Bitmask of WIFI_CLI_FLAG_*
    uint8_t  eapolMask;                                     // Bitmask of EAPOL 4-way handshake msgs (bit 0..3 = M1..M4)
    uint16_t txPkts;                                        // Frames transmitted by client (ToDS=1)
    uint16_t rxPkts;                                        // Frames received by client (FromDS=1)
    uint16_t retryPkts;                                     // Client TX retransmitted frames (Retry bit set)
    uint32_t txBytes;                                       // L2 bytes transmitted by client (sig_len - 4)
    uint32_t rxBytes;                                       // L2 bytes received by client (sig_len - 4)
};

struct WifiProbeRecord {
    uint8_t  mac[6];                                        // Probing STA MAC (unassociated)
    char     ssid[33];                                      // Directed SSID being probed
    int8_t   rssi;
    uint8_t  channel;
};

// Bitmask flags for BleDeviceRecord::flags
#define BLE_FLAG_CONNECTABLE    0x01  // Connectable advertising PDU (ADV_IND / ADV_DIRECT_IND)
#define BLE_FLAG_HAS_TXPOWER    0x02  // AD 0x0A TX Power Level advertised
#define BLE_FLAG_HAS_MFG        0x04  // AD 0xFF Manufacturer Specific Data present
#define BLE_FLAG_DUAL_MODE      0x08  // AD 0x01 Flags indicates BR/EDR + BLE dual-mode

struct BleDeviceRecord {
    uint8_t  addr[6];           // MSB-first display order (addr[0]:...:addr[5])
    char     name[24];          // AD 0x08/0x09 Local Name (empty if not advertised)
    int8_t   rssi;
    int8_t   txPower;           // AD 0x0A TX Power in dBm (valid when BLE_FLAG_HAS_TXPOWER)
    uint8_t  addrType;          // 0=Public, 1=Random Static, 2=RPA, 3=NRPA
    uint8_t  flags;             // Bitmask of BLE_FLAG_*
    uint16_t companyId;         // AD 0xFF Bluetooth SIG Company ID (LE16)
    uint8_t  mfgSubtype;        // First payload byte after Company ID (e.g. Apple Continuity type)
    uint16_t serviceUuid;       // Primary 16-bit Service UUID (AD 0x02/0x03/0x16), 0 if none
    uint16_t appearance;        // AD 0x19 GAP Appearance (0 if none)
};

enum FmBandMode : uint8_t {
    FM_BAND_EU  = 0,  // 87.5 - 108.0 MHz (103 bins)
    FM_BAND_EXT = 1   // 76.0 - 108.0 MHz (161 bins)
};

enum DroneTransport : uint8_t {
    DRONE_TR_WIFI_BCN = 0,
    DRONE_TR_WIFI_NAN = 1,
    DRONE_TR_BLE      = 2
};

// Ordered 4B -> 2B -> 1B for compact 52-byte layout (zero padding)
struct DroneRecord {
    int32_t  lat;               // 1e-7 deg (0 if unavailable)
    int32_t  lon;               // 1e-7 deg (0 if unavailable)
    int32_t  opLat;             // Operator lat 1e-7 deg (0 if unavailable)
    int32_t  opLon;             // Operator lon 1e-7 deg (0 if unavailable)
    int16_t  altM;              // Altitude in meters (-1000 if unavailable)
    uint16_t speedCmS;          // Horizontal speed in cm/s (0xFFFF if unavailable)
    uint8_t  mac[6];
    char     uasId[21];         // 20-char ASTM F3411 UAS ID + NUL
    uint8_t  uaType;            // ASTM F3411 UA Type (0..15)
    uint8_t  transport;         // DroneTransport
    uint8_t  channel;           // Wi-Fi channel (0 for BLE)
    uint8_t  status;            // ASTM F3411 operational status (0..4)
    int8_t   rssi;
};

enum WifiProtoType : uint8_t {
    PROTO_ESPNOW = 0,           // Espressif ESP-NOW (18:FE:34:04)
    PROTO_AWDL   = 1,           // Apple AWDL / AirDrop (00:17:F2:08)
    PROTO_P2P    = 2,           // Wi-Fi Direct P2P (50:6F:9A:09)
    PROTO_WFD    = 3            // Wi-Fi Display / Miracast (50:6F:9A:0A)
};

struct WifiProtoRecord {
    uint16_t pkts;
    uint8_t  mac[6];
    uint8_t  proto;             // WifiProtoType
    uint8_t  channel;
    int8_t   rssi;
};

struct SpectrumSnapshot {
    uint32_t timestampMs;
    uint16_t sweepDurationMs;
    uint16_t seq;
    uint8_t  teaError;                                      // 0 = OK, 2 = I2C NACK (no device), 5 = Read err
    uint8_t  fmBand;                                        // FmBandMode (0=EU, 1=EXT)
    uint8_t  fmBinCount;                                    // 103 (EU) or 161 (EXT)
    uint8_t  fmRssi[GHOSTWAVE_FM_MAX_BINS];                 // Up to 161 bins, ADC signal level 0 to 15
    uint16_t wifiPkts[GHOSTWAVE_WIFI_CHANNELS];             // Management & data packets per channel
    int8_t   wifiMaxRssi[GHOSTWAVE_WIFI_CHANNELS];          // Peak RSSI in dBm (-128 if no traffic)
    int8_t   wifiNoiseFloor[GHOSTWAVE_WIFI_CHANNELS];       // Hardware RF noise floor in dBm per channel
    uint16_t wifiDeauthPkts;                                // Deauth / disassoc frames detected in this sweep
    uint8_t  wifiDeauthChannel;                             // Channel of detected deauth activity (0 if none)
    uint8_t  wifiLockChannel;                               // 0 = normal 1..13 sweep, 1..13 = locked channel
    uint16_t bleDevices;                                    // Active advertising BLE devices observed
    int8_t   bleMaxRssi;                                    // Peak BLE RSSI observed in dBm (-128 if none)
    uint8_t  apCount;                                       // Number of beacon APs discovered in this sweep
    WifiApRecord apList[MAX_DISCOVERED_APS];                // Discovered Wi-Fi networks (SSID, BSSID, Ch, RSSI, Auth)
    uint8_t  clientCount;                                   // Number of client devices discovered in this sweep
    WifiClientRecord clientList[MAX_DISCOVERED_CLIENTS];    // Associated Wi-Fi clients
    uint8_t  probeCount;                                    // Directed Probe Requests captured (unassociated)
    WifiProbeRecord probeList[MAX_DISCOVERED_PROBES];       // Separate from clientList
    uint8_t  bleCount;                                      // Number of unique BLE devices discovered
    BleDeviceRecord bleList[MAX_DISCOVERED_BLE];            // Discovered BLE devices (Name, MAC, RSSI)
    uint8_t  stationCount;                                  // Number of active FM carriers detected
    FmStationRecord stationList[MAX_DISCOVERED_STATIONS];   // Discovered FM stations (Freq, Level, Stereo)
    uint8_t  droneCount;                                    // OpenDroneID / ASTM F3411 drones (Wi-Fi + BLE)
    DroneRecord droneList[MAX_DISCOVERED_DRONES];
    uint8_t  protoCount;                                    // 802.11 P2P / Vendor protocols (ESP-NOW, AWDL, P2P, WFD)
    WifiProtoRecord protoList[MAX_DISCOVERED_PROTOS];

    // Interactive Tuner Status (Active in OP_MODE_TUNER)
    uint8_t  opMode;                                        // OP_MODE_SWEEP, OP_MODE_TUNER, or OP_MODE_BUG_HUNTER
    float    tunerFreq;                                     // Active tuned frequency in MHz
    uint8_t  tunerLevel;                                    // Tuned station ADC level (0-15)
    uint8_t  tunerIfCount;                                  // Tuned station IF counter
    bool     tunerStereo;                                   // Tuned station stereo pilot detected
    bool     tunerIfLock;                                   // Tuned station 225 kHz IF lock
    bool     tunerMute;                                     // Tuner audio muted
    bool     tunerMono;                                     // Tuner force mono

    // RF Bug Hunter Status (Active in OP_MODE_BUG_HUNTER)
    uint8_t         bugNoiseFloor;                          // Ambient RF baseline level
    uint8_t         bugThreatLevel;                         // 0 = Clear, 1 = Suspicious, 2 = Critical
    uint8_t         bugCount;                               // Number of detected suspicious bug transmitters
    BugTargetRecord bugList[MAX_BUG_TARGETS];               // Suspect transmitter records
};

#endif // GHOSTWAVE_TYPES_H
