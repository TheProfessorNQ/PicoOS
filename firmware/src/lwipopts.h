#ifndef PICOOS_LWIPOPTS_H
#define PICOOS_LWIPOPTS_H

#include <stdint.h>

#if defined(PICOOS_FREERTOS_RUNTIME)
#define NO_SYS 0
#else
#define NO_SYS 1
#endif
#define LWIP_DHCP 1
#define LWIP_RAW 1
#define LWIP_UDP 1
#define LWIP_IGMP 1
#if defined(PICOOS_FREERTOS_RUNTIME)
#define LWIP_TCP 1
#define LWIP_SOCKET 1
#define LWIP_NETCONN 1
#define LWIP_SO_RCVBUF 1
// SMB sessions are destroyed only after their copy job has completed/failed.
// Permit explicit zero-linger teardown so unacknowledged traffic from a broken
// session cannot retain server handles and block the next staging-file cleanup.
#define LWIP_SO_LINGER 1
#define LWIP_TIMEVAL_PRIVATE 0
#define LWIP_TCPIP_CORE_LOCKING_INPUT 1
#elif defined(PICOOS_LAB_FIRMWARE)
#define LWIP_TCP 1
#define LWIP_SOCKET 0
#define LWIP_NETCONN 0
#else
#define LWIP_TCP 1
#define LWIP_SOCKET 0
#define LWIP_NETCONN 0
#endif
#define LWIP_DNS 1
#define LWIP_NETIF_HOSTNAME 1
#define LWIP_NETIF_STATUS_CALLBACK 1
#define LWIP_NETIF_LINK_CALLBACK 1
#define LWIP_STATS 0
#define MEM_ALIGNMENT 4
#if defined(PICOOS_FREERTOS_RUNTIME)
#define MEM_SIZE (24U * 1024U)
#define MEMP_NUM_TCP_PCB 4
#define MEMP_NUM_TCP_PCB_LISTEN 2
#define MEMP_NUM_TCP_SEG 32
#define MEMP_NUM_NETCONN 4
#define PBUF_POOL_SIZE 16
#define TCP_MSS 1460
#define TCP_WND (4 * TCP_MSS)
#define TCP_SND_BUF (4 * TCP_MSS)
#define TCP_SND_QUEUELEN 16
#define TCPIP_THREAD_STACKSIZE 1024
#define DEFAULT_THREAD_STACKSIZE 1024
#define DEFAULT_RAW_RECVMBOX_SIZE 8
#define TCPIP_MBOX_SIZE 8
#define DEFAULT_UDP_RECVMBOX_SIZE 8
#define DEFAULT_TCP_RECVMBOX_SIZE 8
#define DEFAULT_ACCEPTMBOX_SIZE 4
#elif defined(PICOOS_LAB_FIRMWARE)
#define MEM_SIZE (24U * 1024U)
#define MEMP_NUM_TCP_PCB 4
#define MEMP_NUM_TCP_PCB_LISTEN 1
#define MEMP_NUM_TCP_SEG 32
#define PBUF_POOL_SIZE 16
#define TCP_MSS 1460
#define TCP_WND (4 * TCP_MSS)
#define TCP_SND_BUF (4 * TCP_MSS)
#define TCP_SND_QUEUELEN 16
#else
#define MEM_SIZE (20U * 1024U)
#define MEMP_NUM_TCP_PCB 2
#define MEMP_NUM_TCP_PCB_LISTEN 1
#define MEMP_NUM_TCP_SEG 16
#define MEMP_NUM_UDP_PCB 6
#define PBUF_POOL_SIZE 12
#define TCP_MSS 1460
#define TCP_WND (2 * TCP_MSS)
#define TCP_SND_BUF (2 * TCP_MSS)
#define TCP_SND_QUEUELEN 8
#endif
#define LWIP_DHCP_DOES_ACD_CHECK 0

// lwIP's internal count excludes application timers. SNTP keeps one timeout
// pending (response/retry or next update). Without its own slot it consumes
// the idle TCP timer's reservation, and the first TCP connection panics.
// Keep this relative to lwIP's configured protocol count, not a fixed total.
#define MEMP_NUM_SYS_TIMEOUT (LWIP_NUM_SYS_TIMEOUT_INTERNAL + 1)

#define SNTP_SERVER_DNS 1
#define SNTP_CHECK_RESPONSE 1
#define SNTP_UPDATE_DELAY 3600000

#ifdef __cplusplus
extern "C" {
#endif
void picoos_sntp_set_system_time(uint32_t seconds, uint32_t microseconds);
#ifdef __cplusplus
}
#endif

#define SNTP_SET_SYSTEM_TIME_US(seconds, microseconds) \
    picoos_sntp_set_system_time((uint32_t)(seconds), (uint32_t)(microseconds))

#endif
