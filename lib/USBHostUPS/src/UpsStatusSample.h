#ifndef UPS_STATUS_SAMPLE_H
#define UPS_STATUS_SAMPLE_H

/**
 * @brief One reading of the values shown in the [UPS] log lines (US-129, US-130).
 *
 * Every value has its own flag: a field the UPS does not serve stays out of the line
 * instead of showing an invented 0 or "--" (issue #100).
 */
struct UpsStatusSample {
    char status[48] = {};   // ups.status text, as the consumer interface gives it
    bool hasCharge = false;
    float charge = 0.0f;    // battery.charge, %
    bool hasRuntime = false;
    float runtime = 0.0f;   // battery.runtime, seconds
    bool hasLoad = false;
    float load = 0.0f;      // ups.load, %
    bool hasInV = false;
    float inV = 0.0f;       // input.voltage, V
    bool hasOutV = false;
    float outV = 0.0f;      // output.voltage, V
};

#endif // UPS_STATUS_SAMPLE_H
