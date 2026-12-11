#ifndef COPROCESSOR_UPLOAD_SESSION_H
#define COPROCESSOR_UPLOAD_SESSION_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "CoprocessorImage.h"

/**
 * @brief What the upload needs from the Wi-Fi coprocessor (ADR 0016, section 5): the update
 * API of ESP-Hosted. The coprocessor writes the image to its other OTA partition, so an update
 * that never ends leaves the old firmware running.
 */
struct ICoprocessorWriter {
    virtual ~ICoprocessorWriter() = default;
    virtual bool begin() = 0;
    virtual bool write(const uint8_t* data, size_t len) = 0;
    virtual bool end() = 0;
};

/**
 * @brief One upload of a Wi-Fi coprocessor firmware from the board page (ADR 0016, section 5).
 *
 * Pure logic, fed by the upload route chunk by chunk: the first CoprocessorImage::HEAD_LEN
 * bytes (they may come in more than one chunk) are checked before anything reaches the
 * coprocessor; a refused file is read to the end and dropped. The first failure is kept and
 * answered by close(). The route logs and turns the response into HTTP.
 */
class CoprocessorUploadSession {
public:
    // HTTP status and the text of the response: error on a failure, version on success
    struct Response {
        int status;
        const char* error;
        const char* version;
    };

    explicit CoprocessorUploadSession(ICoprocessorWriter& writer) : writer_(writer) {}

    // A new upload. target: the coprocessor as it reports itself ("esp32c6")
    void start(bool authorized, const char* target) {
        started_ = true;
        writing_ = false;
        failed_ = false;
        status_ = 0;
        error_[0] = '\0';
        version_[0] = '\0';
        head_len_ = 0;
        written_ = 0;
        snprintf(target_, sizeof(target_), "%s", target ? target : "");
        if (!authorized) fail(401, "Not authenticated");
    }

    // A chunk of the file
    void write(const uint8_t* data, size_t len) {
        if (!started_ || failed_) return;
        if (!writing_) {
            const size_t room = sizeof(head_) - head_len_;
            const size_t take = len < room ? len : room;
            memcpy(head_ + head_len_, data, take);
            head_len_ += take;
            data += take;
            len -= take;
            if (head_len_ < sizeof(head_)) return;
            if (!checkAndBegin()) return;
        }
        writeToCoprocessor(data, len);
    }

    // The file is complete
    void finish() {
        if (!started_ || failed_) return;
        if (!writing_ && !checkAndBegin()) return;
        if (!writer_.end()) fail(500, "The coprocessor refused the image: its old firmware stays");
    }

    // The upload broke off: no end(), the coprocessor keeps booting its old firmware
    void abort() { started_ = false; }

    // The response of the route; ends the session
    Response close() {
        if (!started_) return { 400, "multipart upload required", "" };
        started_ = false;
        if (failed_) return { status_, error_, "" };
        if (!writing_) return { 400, "No file received", "" };
        return { 200, "", version_ };
    }

    // For the log lines of the route
    bool started() const { return started_; }
    bool failed() const { return failed_; }
    const char* error() const { return error_; }
    // The image passed the check: its version ("" before)
    const char* version() const { return version_; }
    uint32_t written() const { return written_; }

private:
    ICoprocessorWriter& writer_;
    bool started_ = false;
    bool writing_ = false;  // the check passed and the coprocessor began the update
    bool failed_ = false;
    int status_ = 0;
    char error_[112] = "";
    char version_[33] = "";
    char target_[16] = "";
    uint8_t head_[CoprocessorImage::HEAD_LEN] = {};
    size_t head_len_ = 0;
    uint32_t written_ = 0;

    void fail(int status, const char* message) {
        if (failed_) return;
        failed_ = true;
        status_ = status;
        snprintf(error_, sizeof(error_), "%s", message);
    }

    bool checkAndBegin() {
        CoprocessorImage::Info info;
        const CoprocessorImage::Result r = CoprocessorImage::check(head_, head_len_, target_, info);
        if (r != CoprocessorImage::Result::OK) {
            char message[sizeof(error_)];
            CoprocessorImage::message(r, info, target_, message, sizeof(message));
            fail(400, message);
            return false;
        }
        snprintf(version_, sizeof(version_), "%s", info.version);
        if (!writer_.begin()) {
            fail(500, "The coprocessor did not start the update: its old firmware stays");
            return false;
        }
        writing_ = true;
        return writeToCoprocessor(head_, head_len_);
    }

    bool writeToCoprocessor(const uint8_t* data, size_t len) {
        if (len == 0) return true;
        if (!writer_.write(data, len)) {
            fail(500, "The coprocessor did not accept the data: its old firmware stays");
            return false;
        }
        written_ += (uint32_t)len;
        return true;
    }
};

#endif  // COPROCESSOR_UPLOAD_SESSION_H
