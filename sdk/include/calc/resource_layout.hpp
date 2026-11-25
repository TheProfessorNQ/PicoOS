#pragma once

#include <calc/capp_format.h>
#include <cstdint>

namespace calc::capp {

constexpr std::uint32_t resource_index_bytes(std::uint32_t size) {
    return 32U * (size / CALC_CAPP_RESOURCE_CHUNK_BYTES +
                  (size % CALC_CAPP_RESOURCE_CHUNK_BYTES != 0U));
}

// A validated layout places all executable sections before the chunk hashes.
constexpr bool valid_resource_layout(std::uint32_t payload, std::uint32_t trailer) {
    return payload >= CALC_CAPP_HEADER_SIZE_V0 && payload % 4U == 0U &&
           payload <= trailer && resource_index_bytes(trailer - payload) <=
               payload - CALC_CAPP_HEADER_SIZE_V0;
}

}  // namespace calc::capp
