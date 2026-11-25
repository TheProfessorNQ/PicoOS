#ifndef PICOOS_LAB_MBEDTLS_ENTROPY_BRIDGE_HPP
#define PICOOS_LAB_MBEDTLS_ENTROPY_BRIDGE_HPP

#include <calc/api.h>

namespace calc::lab {

void configure_mbedtls_entropy(const CalcSecureRandomApi* provider);

}  // namespace calc::lab

#endif

