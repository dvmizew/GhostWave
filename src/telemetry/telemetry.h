#ifndef GHOSTWAVE_TELEMETRY_TELEMETRY_H
#define GHOSTWAVE_TELEMETRY_TELEMETRY_H

#include <stddef.h>
#include <Print.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include "types.h"
#include "drivers/tea5767.h"

struct SystemDiagContext {
    TaskHandle_t rfTask;
    TaskHandle_t telemTask;
    TaskHandle_t loopTask;
    uint8_t      opMode;
    bool         fmEnabled;
    uint8_t      wifiLockCh;
    TeaDiagInfo  tea;
};

class Telemetry {
public:
    static size_t formatJson(const SpectrumSnapshot &snapshot, char *outBuffer, size_t maxLen);
    static size_t streamJson(Print &output, const SpectrumSnapshot &snapshot);
    static size_t formatSystemJson(const SystemDiagContext &ctx, char *outBuffer, size_t maxLen);
    static size_t streamSystemJson(Print &output, const SystemDiagContext &ctx);
};

#endif // GHOSTWAVE_TELEMETRY_TELEMETRY_H
