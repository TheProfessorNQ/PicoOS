#include <calc/ipp_job.hpp>
#include <algorithm>
#include <charconv>
#include <cstdio>
#include <cstring>
#include <limits>

namespace calc::ipp {

CalcResult JobRequest::build(const print::Profile &profile, uint64_t document_bytes) {
    size = 0;
    const auto queue = profile.ipp_path();
    if (!print::valid(profile) || queue.empty())
        return CALC_ERROR_INVALID_ARGUMENT;
    char uri[384]{};
    const int uri_size = std::snprintf(uri, sizeof(uri), "ipp://%s:%u%.*s", profile.host.data(),
                                       static_cast<unsigned>(profile.ipp_port),
                                       static_cast<int>(queue.size()), queue.data());
    if (uri_size <= 0 || static_cast<size_t>(uri_size) >= sizeof(uri))
        return CALC_ERROR_NO_SPACE;
    // Place IPP at the end temporarily, then prepend the exact HTTP length.
    constexpr size_t body_offset = 512;
    size_t pos = body_offset;
    const uint8_t operation[]{2, 0, 0, 2, 0, 0, 0, 1, 1}; // Print-Job, id 1, operation group
    std::copy_n(operation, sizeof(operation), bytes.begin() + pos);
    pos += sizeof(operation);
    const auto attr = [&](uint8_t tag, std::string_view name, std::string_view value) {
        if (bytes.size() - pos < 5 + name.size() + value.size())
            return false;
        bytes[pos++] = tag;
        for (auto field : {name, value}) {
            bytes[pos++] = static_cast<uint8_t>(field.size() >> 8);
            bytes[pos++] = static_cast<uint8_t>(field.size());
            std::memcpy(bytes.data() + pos, field.data(), field.size());
            pos += field.size();
        }
        return true;
    };
    if (!attr(0x47, "attributes-charset", "utf-8") || !attr(0x48, "attributes-natural-language", "en") ||
        !attr(0x45, "printer-uri", uri) || !attr(0x49, "document-format", "image/pwg-raster") ||
        pos == bytes.size())
        return CALC_ERROR_NO_SPACE;
    bytes[pos++] = 3;
    const size_t ipp_size = pos - body_offset;
    if (document_bytes > std::numeric_limits<uint64_t>::max() - ipp_size)
        return CALC_ERROR_NO_SPACE;
    const int http_size =
        std::snprintf(reinterpret_cast<char *>(bytes.data()), body_offset,
                      "POST %.*s HTTP/1.1\r\nHost: %s:%u\r\nContent-Type: application/ipp\r\n"
                      "Content-Length: %llu\r\nConnection: close\r\n\r\n",
                      static_cast<int>(queue.size()), queue.data(), profile.host.data(),
                      static_cast<unsigned>(profile.ipp_port),
                      static_cast<unsigned long long>(document_bytes + ipp_size));
    if (http_size <= 0 || static_cast<size_t>(http_size) >= body_offset)
        return CALC_ERROR_NO_SPACE;
    std::memmove(bytes.data() + http_size, bytes.data() + body_offset, ipp_size);
    size = static_cast<size_t>(http_size) + ipp_size;
    return CALC_OK;
}

void JobReply::finish_line() {
    std::string_view line(line_.data(), line_size_);
    if (!line.ends_with('\r') && !long_line_) {
        result_ = CALC_ERROR_IO;
        return;
    }
    if (!long_line_)
        line.remove_suffix(1);
    if (phase_ == Phase::status) {
        if (!(line.starts_with("HTTP/1.1 200") || line.starts_with("HTTP/1.0 200")) ||
            (line.size() > 12 && line[12] != ' '))
            result_ = CALC_ERROR_IO;
        else
            phase_ = Phase::headers;
    } else if (phase_ == Phase::headers) {
        if (line.empty()) {
            if ((chunked_ && has_length_) || (has_length_ && !body_left_))
                result_ = CALC_ERROR_IO;
            else
                phase_ = chunked_ ? Phase::chunk_size : Phase::body;
        } else {
            const auto colon = line.find(':');
            if (colon == line.npos) {
                result_ = CALC_ERROR_IO;
                return;
            }
            auto name = line.substr(0, colon);
            auto value = line.substr(colon + 1);
            while (!value.empty() && (value.front() == ' ' || value.front() == '\t'))
                value.remove_prefix(1);
            while (!value.empty() && (value.back() == ' ' || value.back() == '\t'))
                value.remove_suffix(1);
            if (name == "transfer-encoding") {
                if (long_line_ || chunked_ || value != "chunked")
                    result_ = CALC_ERROR_IO;
                else
                    chunked_ = true;
            } else if (name == "content-length") {
                const auto [end, error] =
                    std::from_chars(value.data(), value.data() + value.size(), body_left_);
                if (long_line_ || has_length_ || error != std::errc{} ||
                    end != value.data() + value.size())
                    result_ = CALC_ERROR_IO;
                has_length_ = true;
            }
        }
    } else if (phase_ == Phase::trailers) {
        if (line.empty())
            result_ = ipp_done_ ? CALC_OK : CALC_ERROR_IO;
    } else {
        const auto token = line.substr(0, line.find(';'));
        const auto [end, error] =
            std::from_chars(token.data(), token.data() + token.size(), chunk_left_, 16);
        if (long_line_ || error != std::errc{} || end != token.data() + token.size())
            result_ = CALC_ERROR_IO;
        else
            phase_ = chunk_left_ ? Phase::chunk : Phase::trailers;
    }
    line_size_ = 0;
    long_line_ = false;
}

void JobReply::body_byte(uint8_t byte) {
    if (ipp_done_) {
        result_ = CALC_ERROR_IO;
        return;
    }
    if (ipp_bytes_ < 8) {
        const unsigned i = ipp_bytes_++;
        if ((i == 0 && byte != 1 && byte != 2) || (i == 2 && byte != 0) ||
            (i >= 4 && byte != (i == 7 ? 1 : 0)))
            result_ = CALC_ERROR_IO;
        return;
    }
    switch (attr_step_) {
    case 0: // group delimiter, end-of-attributes, or attribute value tag
        if (byte == 3 && ipp_group_)
            ipp_done_ = true;
        else if (!ipp_group_ && byte != 1)
            result_ = CALC_ERROR_IO;
        else if (byte > 0 && byte < 0x10)
            ipp_group_ = true;
        else if (ipp_group_ && byte >= 0x10 && byte <= 0x5f)
            attr_step_ = 1;
        else
            result_ = CALC_ERROR_IO;
        break;
    case 1:
    case 4:
        remaining_ = unsigned(byte) << 8;
        ++attr_step_;
        break;
    case 2:
        remaining_ += byte;
        attr_step_ = remaining_ ? 3 : 4;
        break;
    case 3:
        if (!--remaining_)
            attr_step_ = 4;
        break;
    case 5:
        remaining_ += byte;
        attr_step_ = remaining_ ? 6 : 0;
        break;
    case 6:
        if (!--remaining_)
            attr_step_ = 0;
        break;
    }
}

void JobReply::feed(std::span<const uint8_t> bytes) {
    for (uint8_t byte : bytes) {
        if (result_ != CALC_ERROR_WOULD_BLOCK)
            return;
        switch (phase_) {
        case Phase::status:
        case Phase::headers:
        case Phase::chunk_size:
        case Phase::trailers:
            if (byte == '\n')
                finish_line();
            else if (line_size_ == line_.size())
                long_line_ = true;
            else {
                if (phase_ != Phase::status && byte >= 'A' && byte <= 'Z')
                    byte += 32;
                line_[line_size_++] = static_cast<char>(byte);
            }
            break;
        case Phase::body:
            body_byte(byte);
            if (has_length_) {
                if (!--body_left_ && result_ == CALC_ERROR_WOULD_BLOCK)
                    result_ = ipp_done_ ? CALC_OK : CALC_ERROR_IO;
            } else if (ipp_done_)
                result_ = CALC_OK;
            break;
        case Phase::chunk:
            body_byte(byte);
            if (!--chunk_left_)
                phase_ = Phase::chunk_cr;
            break;
        case Phase::chunk_cr:
            if (byte != '\r')
                result_ = CALC_ERROR_IO;
            phase_ = Phase::chunk_lf;
            break;
        case Phase::chunk_lf:
            if (byte != '\n')
                result_ = CALC_ERROR_IO;
            phase_ = Phase::chunk_size;
            break;
        }
    }
}
} // namespace calc::ipp
