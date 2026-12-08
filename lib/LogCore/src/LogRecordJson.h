#ifndef LOG_RECORD_JSON_H
#define LOG_RECORD_JSON_H

#include <stddef.h>
#include "LogOutput.h"

/**
 * @brief A log line as the JSON payload of the MQTT output (US-168). Pure logic, native tests.
 *
 * Same fields as a line of GET /api/logs: {"id":42,"time":123456,"level":"INFO","msg":"..."}
 * plus "board_time" when the board has the network time (US-118). id is left out for the
 * lines the log task makes itself (id 0), which are not in the System Log. A message too
 * long for the buffer is cut before an escape sequence, so the result is always valid JSON.
 * No allocation: it runs in the log task.
 */
static const size_t MQTT_LOG_PAYLOAD_MAX = 512;

// Length written (without the terminator), or 0 when len cannot hold the fields
size_t formatLogRecordJson(char* out, size_t len, const LogRecord& record, const char* board_time);

#endif  // LOG_RECORD_JSON_H
