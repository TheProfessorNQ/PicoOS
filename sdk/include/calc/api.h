#ifndef CALC_API_H
#define CALC_API_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define CALC_ABI_VERSION_MAJOR 0u
#define CALC_ABI_VERSION_MINOR 28u
#define CALC_ABI_VERSION ((CALC_ABI_VERSION_MAJOR << 16u) | CALC_ABI_VERSION_MINOR)
#define CALC_APPLICATION_ID_SIZE 16u

#if defined(_WIN32)
#define CALC_APP_EXPORT __declspec(dllexport)
#elif defined(__GNUC__) || defined(__clang__)
#define CALC_APP_EXPORT __attribute__((visibility("default")))
#else
#define CALC_APP_EXPORT
#endif

#define CALC_COLOR_RGB(red, green, blue) \
    ((((uint32_t)(red) & 0xffu) << 16u) | (((uint32_t)(green) & 0xffu) << 8u) | \
     ((uint32_t)(blue) & 0xffu))

typedef int32_t CalcResult;

enum {
    CALC_OK = 0,
    CALC_ERROR_INVALID_ARGUMENT = -1,
    CALC_ERROR_UNSUPPORTED = -2,
    CALC_ERROR_IO = -3,
    CALC_ERROR_OUT_OF_MEMORY = -4,
    CALC_ERROR_INCOMPATIBLE_ABI = -5,
    CALC_ERROR_WOULD_BLOCK = -6,
    CALC_ERROR_EXIT_REQUESTED = -7,
    CALC_ERROR_NOT_FOUND = -8,
    CALC_ERROR_ALREADY_EXISTS = -9,
    CALC_ERROR_PERMISSION_DENIED = -10,
    CALC_ERROR_NO_SPACE = -11,
    CALC_ERROR_INVALID_STATE = -12,
    CALC_ERROR_RESOURCE_BUSY = -13,
    CALC_ERROR_PROFILE_RESTRICTION = -14,
    CALC_ERROR_TIMEOUT = -15,
    CALC_ERROR_CANCELLED = -16
};

typedef enum CalcLogLevel {
    CALC_LOG_DEBUG = 0,
    CALC_LOG_INFO = 1,
    CALC_LOG_WARNING = 2,
    CALC_LOG_ERROR = 3
} CalcLogLevel;

typedef struct CalcCoreApi {
    uint32_t struct_size;
    void* context;
    void (*log)(void* context, CalcLogLevel level, const char* message, size_t message_length);
    uint64_t (*monotonic_microseconds)(void* context);
    void (*sleep_milliseconds)(void* context, uint32_t milliseconds);
} CalcCoreApi;

typedef uint32_t CalcColor;

typedef struct CalcDisplayApi {
    uint32_t struct_size;
    void* context;
    uint32_t width;
    uint32_t height;
    CalcResult (*clear)(void* context, CalcColor color);
    CalcResult (*fill_rectangle)(
        void* context,
        int32_t x,
        int32_t y,
        uint32_t width,
        uint32_t height,
        CalcColor color);
    /* ABI 0.10: text is validated UTF-8; text_length is a byte count. */
    CalcResult (*draw_text)(
        void* context,
        int32_t x,
        int32_t y,
        const char* text,
        size_t text_length,
        CalcColor color,
        uint32_t scale);
    CalcResult (*present)(void* context);
    CalcResult (*draw_indexed4)(
        void* context,
        int32_t x,
        int32_t y,
        uint32_t width,
        uint32_t height,
        const CalcColor* palette,
        size_t palette_count,
        const uint8_t* packed_pixels,
        size_t packed_length,
        int32_t transparent_index);
} CalcDisplayApi;

#define CALC_DISPLAY_API_V0_1_SIZE \
    (offsetof(CalcDisplayApi, present) + sizeof(((CalcDisplayApi*)0)->present))
#define CALC_DISPLAY_API_V0_6_SIZE \
    (offsetof(CalcDisplayApi, draw_indexed4) + sizeof(((CalcDisplayApi*)0)->draw_indexed4))

typedef enum CalcInputEventType {
    CALC_INPUT_EVENT_NONE = 0,
    CALC_INPUT_EVENT_KEY_DOWN = 1,
    CALC_INPUT_EVENT_KEY_UP = 2,
    CALC_INPUT_EVENT_TEXT = 3
} CalcInputEventType;

typedef enum CalcKey {
    CALC_KEY_NONE = 0,
    CALC_KEY_UP = 1,
    CALC_KEY_DOWN = 2,
    CALC_KEY_LEFT = 3,
    CALC_KEY_RIGHT = 4,
    CALC_KEY_CONFIRM = 5,
    CALC_KEY_BACK = 6,
    CALC_KEY_MENU = 7,
    CALC_KEY_TAB = 8,
    CALC_KEY_SHIFT = 9,
    CALC_KEY_CONTROL = 10,
    /* F1 retains the historical CALC_KEY_MENU value. */
    CALC_KEY_FUNCTION_2 = 11,
    CALC_KEY_FUNCTION_3 = 12,
    CALC_KEY_FUNCTION_4 = 13,
    CALC_KEY_FUNCTION_5 = 14,
    CALC_KEY_FUNCTION_6 = 15,
    CALC_KEY_FUNCTION_7 = 16,
    CALC_KEY_FUNCTION_8 = 17,
    CALC_KEY_FUNCTION_9 = 18,
    /* Numeric value retained for ABI compatibility; PicoOS reserves F10 as
       the foreground-app exit shortcut and does not deliver it to apps. */
    CALC_KEY_FUNCTION_10 = 19,
    /* ABI 0.15 exposes Alt as a physical/sticky modifier key event. */
    CALC_KEY_ALT = 20,
    /* ABI 0.16 separates the editing key from Escape/navigation. */
    CALC_KEY_BACKSPACE = 21,
    /* Provisional input extension; service layouts are unchanged. */
    CALC_KEY_HOME = 22,
    CALC_KEY_END = 23,
    CALC_KEY_DELETE = 24,
    CALC_KEY_BREAK = 25
} CalcKey;

typedef enum CalcInputModifiers {
    CALC_INPUT_MODIFIER_NONE = 0,
    CALC_INPUT_MODIFIER_SHIFT = 1u << 0u,
    CALC_INPUT_MODIFIER_CONTROL = 1u << 1u,
    CALC_INPUT_MODIFIER_ALT = 1u << 2u
} CalcInputModifiers;

typedef struct CalcInputEvent {
    uint32_t struct_size;
    uint32_t type;
    uint32_t key;
    uint32_t modifiers;
    uint32_t codepoint;
    uint64_t timestamp_microseconds;
} CalcInputEvent;

/* ABI 0.16 input semantics are documented in docs/KEYBOARD.md. Printable
   physical keys use CALC_KEY_NONE plus codepoint for KEY_DOWN/KEY_UP and also
   emit TEXT. Repeated KEY_DOWN/TEXT pairs retain release-driven held state.
   CALC_KEY_BACK is Escape/navigation; CALC_KEY_BACKSPACE is editing only. */

typedef struct CalcInputApi {
    uint32_t struct_size;
    void* context;
    CalcResult (*poll_event)(void* context, CalcInputEvent* event);
} CalcInputApi;

typedef uint32_t CalcFileHandle;

#define CALC_INVALID_FILE_HANDLE 0u

typedef enum CalcFileOpenFlags {
    CALC_FILE_OPEN_READ = 1u << 0u,
    CALC_FILE_OPEN_WRITE = 1u << 1u,
    CALC_FILE_OPEN_CREATE = 1u << 2u,
    CALC_FILE_OPEN_TRUNCATE = 1u << 3u,
    CALC_FILE_OPEN_EXCLUSIVE = 1u << 4u
} CalcFileOpenFlags;

typedef enum CalcFileSeekOrigin {
    CALC_FILE_SEEK_BEGIN = 0,
    CALC_FILE_SEEK_CURRENT = 1,
    CALC_FILE_SEEK_END = 2
} CalcFileSeekOrigin;

typedef enum CalcFileInfoFlags {
    CALC_FILE_INFO_NONE = 0,
    CALC_FILE_INFO_DIRECTORY = 1u << 0u
} CalcFileInfoFlags;

typedef struct CalcFileInfo {
    uint32_t struct_size;
    uint32_t flags;
    uint64_t size;
} CalcFileInfo;

typedef struct CalcFilesApi {
    uint32_t struct_size;
    void* context;
    CalcResult (*open)(void* context, const char* path, size_t path_length,
                       uint32_t flags, CalcFileHandle* handle);
    CalcResult (*close)(void* context, CalcFileHandle handle);
    CalcResult (*read)(void* context, CalcFileHandle handle, void* destination,
                       size_t capacity, size_t* bytes_read);
    CalcResult (*write)(void* context, CalcFileHandle handle, const void* source,
                        size_t length, size_t* bytes_written);
    CalcResult (*seek)(void* context, CalcFileHandle handle, int64_t offset,
                       uint32_t origin, uint64_t* position);
    CalcResult (*flush)(void* context, CalcFileHandle handle);
    CalcResult (*stat)(void* context, const char* path, size_t path_length,
                       CalcFileInfo* info);
    CalcResult (*remove)(void* context, const char* path, size_t path_length);
    CalcResult (*rename)(void* context, const char* old_path, size_t old_path_length,
                         const char* new_path, size_t new_path_length);
    CalcResult (*make_directory)(void* context, const char* path, size_t path_length);
    CalcResult (*replace)(void* context, const char* path, size_t path_length,
                          const void* data, size_t data_length);
} CalcFilesApi;

/*
 * Shared files are published beneath a durable application-ID namespace.
 * Version 0 applications are trusted: any application may read or replace a
 * named record when it knows the owning application ID. Paths use the same
 * validation rules as CalcFilesApi. read reports the required size through
 * data_size and returns CALC_ERROR_NO_SPACE when capacity is insufficient.
 */
typedef struct CalcSharedFilesApi {
    uint32_t struct_size;
    void* context;
    CalcResult (*read)(void* context, const uint8_t owner_application_id[CALC_APPLICATION_ID_SIZE],
                       const char* path, size_t path_length, void* destination,
                       size_t capacity, size_t* data_size);
    CalcResult (*replace)(void* context,
                          const uint8_t owner_application_id[CALC_APPLICATION_ID_SIZE],
                          const char* path, size_t path_length,
                          const void* data, size_t data_length);
} CalcSharedFilesApi;

typedef enum CalcWallClockFlags {
    CALC_WALL_CLOCK_NONE = 0,
    CALC_WALL_CLOCK_KNOWN = 1u << 0u,
    CALC_WALL_CLOCK_MANUALLY_SET = 1u << 1u,
    CALC_WALL_CLOCK_NETWORK_SYNCHRONIZED = 1u << 2u,
    CALC_WALL_CLOCK_HOST_PROVIDED = 1u << 3u
} CalcWallClockFlags;

typedef struct CalcWallClock {
    uint32_t struct_size;
    uint32_t flags;
    int64_t unix_seconds;
    uint32_t nanoseconds;
    int32_t utc_offset_minutes;
} CalcWallClock;

typedef struct CalcTimeApi {
    uint32_t struct_size;
    void* context;
    CalcResult (*wall_clock)(void* context, CalcWallClock* clock);
} CalcTimeApi;

typedef struct CalcAudioApi {
    uint32_t struct_size;
    void* context;
    CalcResult (*play_tone)(void* context, uint32_t frequency_hz,
                            uint32_t duration_milliseconds, uint32_t volume);
    CalcResult (*stop)(void* context);
    CalcResult (*is_playing)(void* context, uint32_t* playing);
} CalcAudioApi;

typedef enum CalcMemoryProperties {
    CALC_MEMORY_PROPERTY_NONE = 0,
    CALC_MEMORY_PROPERTY_READABLE = 1u << 0u,
    CALC_MEMORY_PROPERTY_WRITABLE = 1u << 1u,
    CALC_MEMORY_PROPERTY_VOLATILE = 1u << 2u,
    CALC_MEMORY_PROPERTY_EXTERNAL = 1u << 3u
} CalcMemoryProperties;

/*
 * Optional external data memory. Version 0.8 provides at most one region to
 * the foreground application. The region is volatile, is not executable, and
 * carries no DMA-safety guarantee. preferred_bytes is a best-effort request;
 * zero requests all currently available bytes. The granted size is never less
 * than minimum_bytes. PicoOS automatically releases the region on app exit.
 */
typedef struct CalcMemoryInfo {
    uint32_t struct_size;
    uint32_t properties;
    uint64_t capacity_bytes;
    uint64_t available_bytes;
    uint32_t alignment_bytes;
    uint32_t reserved;
} CalcMemoryInfo;

typedef struct CalcMemoryRegion {
    uint32_t struct_size;
    uint32_t properties;
    void* data;
    size_t size;
} CalcMemoryRegion;

typedef struct CalcMemoryApi {
    uint32_t struct_size;
    void* context;
    CalcResult (*query_external)(void* context, CalcMemoryInfo* info);
    CalcResult (*acquire_external)(void* context, size_t minimum_bytes,
                                   size_t preferred_bytes, CalcMemoryRegion* region);
    CalcResult (*release_external)(void* context, void* data);
} CalcMemoryApi;

/*
 * Narrow, OS-owned file export service introduced provisionally in ABI 0.9.
 * The application supplies a closed file from its private data directory and
 * a proposed filename. PicoOS owns destination selection, credentials, and the
 * transport. Version 0 supports one foreground job at a time.
 */
typedef uint32_t CalcNetworkExportHandle;

#define CALC_INVALID_NETWORK_EXPORT_HANDLE 0u

typedef enum CalcNetworkExportState {
    CALC_NETWORK_EXPORT_CONNECTING = 1,
    CALC_NETWORK_EXPORT_TRANSFERRING = 2,
    CALC_NETWORK_EXPORT_PUBLISHING = 3,
    CALC_NETWORK_EXPORT_COMPLETED = 4,
    CALC_NETWORK_EXPORT_FAILED = 5,
    CALC_NETWORK_EXPORT_CANCELLED = 6
} CalcNetworkExportState;

typedef struct CalcNetworkExportStatus {
    uint32_t struct_size;
    uint32_t state;
    CalcResult result;
    uint32_t reserved;
    uint64_t bytes_transferred;
    uint64_t bytes_total;
} CalcNetworkExportStatus;

typedef struct CalcNetworkExportApi {
    uint32_t struct_size;
    void* context;
    CalcResult (*request)(void* context, const char* local_path, size_t local_path_length,
                          const char* proposed_filename, size_t proposed_filename_length,
                          CalcNetworkExportHandle* handle);
    CalcResult (*status)(void* context, CalcNetworkExportHandle handle,
                         CalcNetworkExportStatus* status);
    CalcResult (*cancel)(void* context, CalcNetworkExportHandle handle);
    CalcResult (*release)(void* context, CalcNetworkExportHandle handle);
} CalcNetworkExportApi;

#define CALC_NETWORK_EXPORT_API_V0_9_SIZE \
    (offsetof(CalcNetworkExportApi, release) + sizeof(((CalcNetworkExportApi*)0)->release))

/*
 * OS-owned SMB import service introduced provisionally in ABI 0.19. The app
 * supplies only a destination directory inside its private data root. PicoOS
 * owns remote browsing and returns the final local relative path in status.
 */
typedef uint32_t CalcNetworkImportHandle;

#define CALC_INVALID_NETWORK_IMPORT_HANDLE 0u
#define CALC_NETWORK_IMPORT_LOCAL_PATH_CAPACITY 241u

typedef enum CalcNetworkImportState {
    CALC_NETWORK_IMPORT_CONNECTING = 1,
    CALC_NETWORK_IMPORT_TRANSFERRING = 2,
    CALC_NETWORK_IMPORT_PUBLISHING = 3,
    CALC_NETWORK_IMPORT_COMPLETED = 4,
    CALC_NETWORK_IMPORT_FAILED = 5,
    CALC_NETWORK_IMPORT_CANCELLED = 6
} CalcNetworkImportState;

typedef struct CalcNetworkImportStatus {
    uint32_t struct_size;
    uint32_t state;
    CalcResult result;
    uint32_t local_path_length;
    uint64_t bytes_transferred;
    uint64_t bytes_total;
    char local_path[CALC_NETWORK_IMPORT_LOCAL_PATH_CAPACITY];
} CalcNetworkImportStatus;

typedef struct CalcNetworkImportApi {
    uint32_t struct_size;
    void* context;
    CalcResult (*request)(void* context, const char* local_directory,
                          size_t local_directory_length,
                          CalcNetworkImportHandle* handle);
    CalcResult (*status)(void* context, CalcNetworkImportHandle handle,
                         CalcNetworkImportStatus* status);
    CalcResult (*cancel)(void* context, CalcNetworkImportHandle handle);
    CalcResult (*release)(void* context, CalcNetworkImportHandle handle);
} CalcNetworkImportApi;

#define CALC_NETWORK_IMPORT_API_V0_19_SIZE \
    (offsetof(CalcNetworkImportApi, release) + sizeof(((CalcNetworkImportApi*)0)->release))

/*
 * Optional logical accessory broker introduced provisionally in ABI 0.11.
 * Endpoint identifiers describe OS-approved logical connections, never GPIO
 * numbers, connector pins, peripheral instances, PIO state machines, or DMA.
 * Version 0.11 advertises at most one active app-owned job. Request payloads
 * are copied before request returns and completed results are retrieved later.
 */
typedef uint32_t CalcAccessoryEndpointId;
typedef uint32_t CalcAccessoryLease;
typedef uint32_t CalcAccessoryJobHandle;

#define CALC_INVALID_ACCESSORY_ENDPOINT_ID 0u
#define CALC_INVALID_ACCESSORY_LEASE 0u
#define CALC_INVALID_ACCESSORY_JOB_HANDLE 0u
#define CALC_ACCESSORY_ENDPOINT_NAME_CAPACITY 32u

typedef uint64_t CalcAccessoryOperation;

#define CALC_ACCESSORY_OPERATION_DIAGNOSTIC_ECHO (UINT64_C(1) << 0u)
#define CALC_ACCESSORY_OPERATION_DIGITAL_INPUT (UINT64_C(1) << 1u)
#define CALC_ACCESSORY_OPERATION_DIGITAL_OUTPUT (UINT64_C(1) << 2u)
#define CALC_ACCESSORY_OPERATION_ANALOG_INPUT (UINT64_C(1) << 3u)
#define CALC_ACCESSORY_OPERATION_PWM_OUTPUT (UINT64_C(1) << 4u)
#define CALC_ACCESSORY_OPERATION_WAVEFORM_TRANSMIT (UINT64_C(1) << 5u)
#define CALC_ACCESSORY_OPERATION_WAVEFORM_CAPTURE (UINT64_C(1) << 6u)
#define CALC_ACCESSORY_OPERATION_UART_TRANSACTION (UINT64_C(1) << 7u)
#define CALC_ACCESSORY_OPERATION_I2C_TRANSACTION (UINT64_C(1) << 8u)
#define CALC_ACCESSORY_OPERATION_SPI_TRANSACTION (UINT64_C(1) << 9u)

typedef enum CalcAccessoryEndpointFlags {
    CALC_ACCESSORY_ENDPOINT_NONE = 0,
    CALC_ACCESSORY_ENDPOINT_BUILT_IN = 1u << 0u,
    CALC_ACCESSORY_ENDPOINT_DETECTED = 1u << 1u,
    CALC_ACCESSORY_ENDPOINT_CONFIGURED = 1u << 2u,
    CALC_ACCESSORY_ENDPOINT_SIMULATED = 1u << 3u,
    CALC_ACCESSORY_ENDPOINT_SERVICE_MANAGED = 1u << 4u
} CalcAccessoryEndpointFlags;

typedef struct CalcAccessoryEndpointDescriptor {
    uint32_t struct_size;
    CalcAccessoryEndpointId endpoint_id;
    uint32_t profile_revision;
    uint32_t flags;
    CalcAccessoryOperation operations;
    uint64_t conflict_groups;
    uint32_t minimum_logic_millivolts;
    uint32_t maximum_logic_millivolts;
    uint32_t maximum_request_bytes;
    uint32_t maximum_result_bytes;
    uint32_t maximum_job_milliseconds;
    uint32_t queue_depth;
    char name[CALC_ACCESSORY_ENDPOINT_NAME_CAPACITY];
} CalcAccessoryEndpointDescriptor;

typedef struct CalcAccessoryJobRequest {
    uint32_t struct_size;
    uint32_t flags;
    uint32_t timeout_milliseconds;
    uint32_t reserved;
    const void* data;
    size_t data_size;
    size_t result_capacity;
} CalcAccessoryJobRequest;

typedef enum CalcAccessoryJobState {
    CALC_ACCESSORY_JOB_QUEUED = 1,
    CALC_ACCESSORY_JOB_ACTIVE = 2,
    CALC_ACCESSORY_JOB_COMPLETED = 3,
    CALC_ACCESSORY_JOB_FAILED = 4,
    CALC_ACCESSORY_JOB_CANCELLED = 5,
    CALC_ACCESSORY_JOB_TIMED_OUT = 6
} CalcAccessoryJobState;

typedef struct CalcAccessoryJobStatus {
    uint32_t struct_size;
    uint32_t state;
    CalcResult result;
    uint32_t flags;
    uint64_t units_completed;
    uint64_t units_total;
    size_t result_size;
} CalcAccessoryJobStatus;

/* Typed synchronous serial-bus operations appended in ABI 0.18. */
typedef struct CalcAccessoryI2cLimits {
    uint32_t struct_size;
    uint32_t minimum_clock_hz;
    uint32_t maximum_clock_hz;
    uint32_t maximum_write_bytes;
    uint32_t maximum_read_bytes;
    uint32_t flags;
    uint32_t reserved[2];
} CalcAccessoryI2cLimits;

#define CALC_ACCESSORY_I2C_REPEATED_START (1u << 0u)

typedef struct CalcAccessoryI2cTransfer {
    uint32_t struct_size;
    uint32_t clock_hz;
    uint16_t address;
    uint16_t flags;
    uint32_t timeout_milliseconds;
    const void* write_data;
    size_t write_size;
    void* read_data;
    size_t read_size;
} CalcAccessoryI2cTransfer;

#define CALC_ACCESSORY_SPI_MODE_0 (1u << 0u)
#define CALC_ACCESSORY_SPI_MODE_1 (1u << 1u)
#define CALC_ACCESSORY_SPI_MODE_2 (1u << 2u)
#define CALC_ACCESSORY_SPI_MODE_3 (1u << 3u)
#define CALC_ACCESSORY_SPI_MSB_FIRST (1u << 0u)
#define CALC_ACCESSORY_SPI_LSB_FIRST (1u << 1u)

typedef struct CalcAccessorySpiLimits {
    uint32_t struct_size;
    uint32_t minimum_clock_hz;
    uint32_t maximum_clock_hz;
    uint32_t maximum_transfer_bytes;
    uint32_t mode_mask;
    uint32_t bit_order_mask;
    uint32_t flags;
    uint32_t reserved;
} CalcAccessorySpiLimits;

typedef struct CalcAccessorySpiTransfer {
    uint32_t struct_size;
    uint32_t clock_hz;
    uint8_t mode;
    uint8_t bit_order;
    uint16_t flags;
    uint32_t timeout_milliseconds;
    const void* transmit_data;
    void* receive_data;
    size_t size;
} CalcAccessorySpiTransfer;

/* GPIO leases begin as high-impedance inputs. Configure before reading/writing.
 * Digital read is 0/1; analog read is raw 0..4095 (nominal reference 3300 mV).
 * Pulls apply to digital inputs only. Output initial_value is latched before
 * enabling drive. Release/app exit always returns the pin to input, no pulls. */
typedef enum CalcGpioPull {
    CALC_GPIO_PULL_NONE = 0, CALC_GPIO_PULL_UP = 1, CALC_GPIO_PULL_DOWN = 2
} CalcGpioPull;
typedef struct CalcGpioConfiguration {
    uint32_t struct_size;
    uint32_t pull;
    uint32_t initial_value;
    uint32_t reserved;
} CalcGpioConfiguration;

typedef struct CalcAccessoryIoApi {
    uint32_t struct_size;
    void* context;
    CalcResult (*endpoint_count)(void* context, uint32_t* count);
    CalcResult (*describe_endpoint)(void* context, uint32_t index,
                                    CalcAccessoryEndpointDescriptor* descriptor);
    CalcResult (*acquire)(void* context, CalcAccessoryEndpointId endpoint_id,
                          CalcAccessoryOperation operation, CalcAccessoryLease* lease);
    CalcResult (*release_lease)(void* context, CalcAccessoryLease lease);
    CalcResult (*request)(void* context, CalcAccessoryLease lease,
                          const CalcAccessoryJobRequest* request,
                          CalcAccessoryJobHandle* handle);
    CalcResult (*status)(void* context, CalcAccessoryJobHandle handle,
                         CalcAccessoryJobStatus* status);
    CalcResult (*read_result)(void* context, CalcAccessoryJobHandle handle,
                              void* destination, size_t capacity, size_t* result_size);
    CalcResult (*cancel)(void* context, CalcAccessoryJobHandle handle);
    CalcResult (*release_job)(void* context, CalcAccessoryJobHandle handle);
    CalcResult (*query_i2c_limits)(void* context, CalcAccessoryEndpointId endpoint_id,
                                   CalcAccessoryI2cLimits* limits);
    CalcResult (*i2c_transfer)(void* context, CalcAccessoryLease lease,
                               const CalcAccessoryI2cTransfer* transfer);
    CalcResult (*query_spi_limits)(void* context, CalcAccessoryEndpointId endpoint_id,
                                   CalcAccessorySpiLimits* limits);
    CalcResult (*spi_transfer)(void* context, CalcAccessoryLease lease,
                               const CalcAccessorySpiTransfer* transfer);
    CalcResult (*gpio_configure)(void* context, CalcAccessoryLease lease,
                                const CalcGpioConfiguration* configuration);
    CalcResult (*gpio_read)(void* context, CalcAccessoryLease lease, uint32_t* value);
    CalcResult (*gpio_write)(void* context, CalcAccessoryLease lease, uint32_t value);
} CalcAccessoryIoApi;

#define CALC_ACCESSORY_IO_API_V0_11_SIZE \
    (offsetof(CalcAccessoryIoApi, release_job) + sizeof(((CalcAccessoryIoApi*)0)->release_job))
#define CALC_ACCESSORY_IO_API_V0_18_SIZE \
    (offsetof(CalcAccessoryIoApi, spi_transfer) + sizeof(((CalcAccessoryIoApi*)0)->spi_transfer))

/*
 * Carrier-aware infrared service introduced provisionally in ABI 0.11. The
 * service is layered over OS-owned accessory leases. Durations alternate mark,
 * space, beginning with mark, and are expressed in microseconds.
 */
typedef uint32_t CalcInfraredHandle;

#define CALC_INVALID_INFRARED_HANDLE 0u

typedef uint64_t CalcInfraredCapabilities;

#define CALC_INFRARED_CAPABILITY_TRANSMIT (UINT64_C(1) << 0u)
#define CALC_INFRARED_CAPABILITY_RAW_CARRIER_CAPTURE (UINT64_C(1) << 1u)
#define CALC_INFRARED_CAPABILITY_ENVELOPE_CAPTURE (UINT64_C(1) << 2u)

typedef struct CalcInfraredLimits {
    uint32_t struct_size;
    uint32_t flags;
    CalcInfraredCapabilities capabilities;
    uint32_t minimum_carrier_hz;
    uint32_t maximum_carrier_hz;
    uint32_t carrier_resolution_hz;
    uint32_t minimum_duty_per_mille;
    uint32_t maximum_duty_per_mille;
    uint32_t minimum_duration_microseconds;
    uint32_t maximum_duration_microseconds;
    uint32_t maximum_duration_count;
    uint32_t maximum_repeat_count;
    uint64_t maximum_transmit_microseconds;
    uint32_t maximum_capture_milliseconds;
    uint32_t maximum_continuous_mark_microseconds;
} CalcInfraredLimits;

typedef struct CalcInfraredTransmitRequest {
    uint32_t struct_size;
    uint32_t flags;
    uint32_t carrier_hz;
    uint32_t duty_per_mille;
    const uint32_t* initial_durations_microseconds;
    size_t initial_duration_count;
    const uint32_t* repeat_durations_microseconds;
    size_t repeat_duration_count;
    uint32_t repeat_count;
    uint32_t inter_frame_gap_microseconds;
} CalcInfraredTransmitRequest;

typedef struct CalcInfraredCaptureRequest {
    uint32_t struct_size;
    uint32_t flags;
    uint32_t timeout_milliseconds;
    uint32_t idle_gap_microseconds;
    uint32_t maximum_duration_count;
    uint32_t reserved;
} CalcInfraredCaptureRequest;

typedef enum CalcInfraredJobKind {
    CALC_INFRARED_JOB_TRANSMIT = 1,
    CALC_INFRARED_JOB_CAPTURE = 2
} CalcInfraredJobKind;

typedef enum CalcInfraredJobState {
    CALC_INFRARED_JOB_QUEUED = 1,
    CALC_INFRARED_JOB_ACTIVE = 2,
    CALC_INFRARED_JOB_COMPLETED = 3,
    CALC_INFRARED_JOB_FAILED = 4,
    CALC_INFRARED_JOB_CANCELLED = 5,
    CALC_INFRARED_JOB_TIMED_OUT = 6
} CalcInfraredJobState;

typedef enum CalcInfraredStatusFlags {
    CALC_INFRARED_STATUS_NONE = 0,
    CALC_INFRARED_STATUS_CARRIER_UNKNOWN = 1u << 0u,
    CALC_INFRARED_STATUS_TRUNCATED = 1u << 1u,
    CALC_INFRARED_STATUS_OVERFLOW = 1u << 2u,
    CALC_INFRARED_STATUS_UNSTABLE = 1u << 3u
} CalcInfraredStatusFlags;

typedef struct CalcInfraredStatus {
    uint32_t struct_size;
    uint32_t kind;
    uint32_t state;
    uint32_t flags;
    CalcResult result;
    uint32_t carrier_hz;
    uint32_t duty_per_mille;
    uint32_t quality_per_mille;
    uint32_t repeats_completed;
    uint32_t repeats_total;
    uint32_t duration_count;
    uint32_t observed_duration_count;
    uint64_t elapsed_microseconds;
} CalcInfraredStatus;

typedef struct CalcInfraredApi {
    uint32_t struct_size;
    void* context;
    CalcResult (*query_limits)(void* context, CalcInfraredLimits* limits);
    CalcResult (*request_transmit)(void* context,
                                   const CalcInfraredTransmitRequest* request,
                                   CalcInfraredHandle* handle);
    CalcResult (*request_capture)(void* context,
                                  const CalcInfraredCaptureRequest* request,
                                  CalcInfraredHandle* handle);
    CalcResult (*status)(void* context, CalcInfraredHandle handle,
                         CalcInfraredStatus* status);
    CalcResult (*read_capture)(void* context, CalcInfraredHandle handle,
                               uint32_t* durations_microseconds, size_t capacity,
                               size_t* duration_count);
    CalcResult (*cancel)(void* context, CalcInfraredHandle handle);
    CalcResult (*release)(void* context, CalcInfraredHandle handle);
} CalcInfraredApi;

#define CALC_INFRARED_API_V0_11_SIZE \
    (offsetof(CalcInfraredApi, release) + sizeof(((CalcInfraredApi*)0)->release))

/*
 * Bounded, OS-owned TCP byte stream introduced provisionally in ABI 0.12.
 * The application supplies an IPv4 peer and port. PicoOS owns the network
 * adapter, socket allocation, connection timeout, nonblocking I/O, and cleanup.
 * Version 0.12 supports one foreground stream and never exposes W5500 sockets
 * or registers to application code.
 */
typedef uint32_t CalcTcpStreamHandle;

#define CALC_INVALID_TCP_STREAM_HANDLE 0u
#define CALC_TCP_STREAM_MAXIMUM_IO_BYTES 1024u

typedef enum CalcTcpStreamState {
    CALC_TCP_STREAM_CONNECTING = 1,
    CALC_TCP_STREAM_CONNECTED = 2,
    CALC_TCP_STREAM_PEER_CLOSED = 3,
    CALC_TCP_STREAM_FAILED = 4
} CalcTcpStreamState;

typedef struct CalcTcpStreamOpenRequest {
    uint32_t struct_size;
    uint32_t flags;
    uint8_t ipv4_address[4];
    uint16_t port;
    uint16_t reserved;
    uint32_t timeout_milliseconds;
} CalcTcpStreamOpenRequest;

/* Optional, mutually exclusive interface selection for numeric connections. */
#define CALC_TCP_OPEN_ETHERNET_ONLY 1u
#define CALC_TCP_OPEN_WIFI_ONLY 2u

typedef struct CalcTcpStreamStatus {
    uint32_t struct_size;
    uint32_t state;
    CalcResult result;
    uint32_t flags;
    uint64_t bytes_sent;
    uint64_t bytes_received;
} CalcTcpStreamStatus;

typedef struct CalcTcpStreamApi {
    uint32_t struct_size;
    void* context;
    CalcResult (*open)(void* context, const CalcTcpStreamOpenRequest* request,
                       CalcTcpStreamHandle* handle);
    CalcResult (*status)(void* context, CalcTcpStreamHandle handle,
                         CalcTcpStreamStatus* status);
    CalcResult (*write)(void* context, CalcTcpStreamHandle handle,
                        const void* data, size_t data_size, size_t* bytes_written);
    CalcResult (*read)(void* context, CalcTcpStreamHandle handle,
                       void* destination, size_t capacity, size_t* bytes_read);
    CalcResult (*close)(void* context, CalcTcpStreamHandle handle);
    /* ABI0.26: bounded NUL-terminated ASCII hostname; same asynchronous handle,
     * route policy and total timeout as numeric open. No implicit DNS server. */
    CalcResult (*open_hostname)(void* context, const char* hostname, uint16_t port,
                               uint32_t timeout_milliseconds, CalcTcpStreamHandle* handle);
} CalcTcpStreamApi;

#define CALC_TCP_STREAM_API_V0_12_SIZE \
    (offsetof(CalcTcpStreamApi, close) + sizeof(((CalcTcpStreamApi*)0)->close))

/*
 * OS-owned paged-document service introduced provisionally in ABI 0.13.
 * Version 0.13 creates streamed PDF files in the calling app's private data
 * directory. The drawing contract is format-neutral so later ABI additions can
 * target an OS-selected printer backend without changing application layouts.
 */
typedef uint32_t CalcDocumentHandle;

#define CALC_INVALID_DOCUMENT_HANDLE 0u

typedef enum CalcDocumentFormat {
    CALC_DOCUMENT_FORMAT_PDF = 1
} CalcDocumentFormat;

typedef struct CalcDocumentPage {
    uint32_t struct_size;
    uint32_t width_points;
    uint32_t height_points;
    uint32_t reserved;
} CalcDocumentPage;

typedef struct CalcDocumentApi {
    uint32_t struct_size;
    void* context;
    CalcResult (*begin_file)(void* context, const char* path, size_t path_length,
                             uint32_t format, CalcDocumentHandle* handle);
    CalcResult (*begin_page)(void* context, CalcDocumentHandle handle,
                             const CalcDocumentPage* page);
    CalcResult (*fill_rectangle)(void* context, CalcDocumentHandle handle,
                                 int32_t x, int32_t y, uint32_t width,
                                 uint32_t height, CalcColor color);
    CalcResult (*stroke_rectangle)(void* context, CalcDocumentHandle handle,
                                   int32_t x, int32_t y, uint32_t width,
                                   uint32_t height, uint32_t line_width,
                                   CalcColor color);
    CalcResult (*draw_line)(void* context, CalcDocumentHandle handle,
                            int32_t x1, int32_t y1, int32_t x2, int32_t y2,
                            uint32_t line_width, CalcColor color);
    CalcResult (*draw_text)(void* context, CalcDocumentHandle handle,
                            int32_t x, int32_t y, const char* utf8,
                            size_t utf8_length, uint32_t scale,
                            CalcColor color);
    CalcResult (*end_page)(void* context, CalcDocumentHandle handle);
    CalcResult (*finish)(void* context, CalcDocumentHandle handle);
    CalcResult (*cancel)(void* context, CalcDocumentHandle handle);
} CalcDocumentApi;

#define CALC_DOCUMENT_API_V0_13_SIZE \
    (offsetof(CalcDocumentApi, cancel) + sizeof(((CalcDocumentApi*)0)->cancel))

/*
 * OS-owned semantic printing service introduced provisionally in ABI 0.14.
 * Applications describe pages; PicoOS selects the saved default printer,
 * output language, staging storage, and Wi-Fi transport. Only one foreground
 * print document/job is exposed in version 0.14.
 */
typedef uint32_t CalcPrintHandle;
typedef uint32_t CalcPrintJobHandle;

#define CALC_INVALID_PRINT_HANDLE 0u
#define CALC_INVALID_PRINT_JOB_HANDLE 0u

typedef struct CalcPrintRequest {
    uint32_t struct_size;
    uint32_t flags;
    uint32_t reserved[2];
} CalcPrintRequest;

typedef enum CalcPrintJobState {
    CALC_PRINT_JOB_CONNECTING = 1,
    CALC_PRINT_JOB_SENDING = 2,
    CALC_PRINT_JOB_COMPLETED = 3,
    CALC_PRINT_JOB_FAILED = 4,
    CALC_PRINT_JOB_CANCELLED = 5
} CalcPrintJobState;

typedef struct CalcPrintJobStatus {
    uint32_t struct_size;
    uint32_t state;
    CalcResult result;
    uint32_t reserved;
    uint64_t bytes_sent;
    uint64_t bytes_total;
} CalcPrintJobStatus;

typedef struct CalcPrintApi {
    uint32_t struct_size;
    void* context;
    CalcResult (*begin_default)(void* context, const CalcPrintRequest* request,
                                CalcPrintHandle* handle);
    CalcResult (*begin_page)(void* context, CalcPrintHandle handle,
                             const CalcDocumentPage* page);
    CalcResult (*fill_rectangle)(void* context, CalcPrintHandle handle,
                                 int32_t x, int32_t y, uint32_t width,
                                 uint32_t height, CalcColor color);
    CalcResult (*stroke_rectangle)(void* context, CalcPrintHandle handle,
                                   int32_t x, int32_t y, uint32_t width,
                                   uint32_t height, uint32_t line_width,
                                   CalcColor color);
    CalcResult (*draw_line)(void* context, CalcPrintHandle handle,
                            int32_t x1, int32_t y1, int32_t x2, int32_t y2,
                            uint32_t line_width, CalcColor color);
    CalcResult (*draw_text)(void* context, CalcPrintHandle handle,
                            int32_t x, int32_t y, const char* utf8,
                            size_t utf8_length, uint32_t scale,
                            CalcColor color);
    CalcResult (*end_page)(void* context, CalcPrintHandle handle);
    CalcResult (*submit)(void* context, CalcPrintHandle handle,
                         CalcPrintJobHandle* job);
    CalcResult (*cancel_document)(void* context, CalcPrintHandle handle);
    CalcResult (*status)(void* context, CalcPrintJobHandle job,
                         CalcPrintJobStatus* status);
    CalcResult (*cancel_job)(void* context, CalcPrintJobHandle job);
    CalcResult (*release_job)(void* context, CalcPrintJobHandle job);
} CalcPrintApi;

#define CALC_PRINT_API_V0_14_SIZE \
    (offsetof(CalcPrintApi, release_job) + sizeof(((CalcPrintApi*)0)->release_job))

/* Immutable, package-scoped resources introduced provisionally in ABI 0.17. */
typedef uint32_t CalcResourceHandle;

#define CALC_INVALID_RESOURCE_HANDLE 0u
#define CALC_RESOURCE_MAX_READ_BYTES 4096u

typedef struct CalcResourcesApi {
    uint32_t struct_size;
    void* context;
    CalcResult (*open)(void* context, const char* name, size_t name_length,
                       CalcResourceHandle* handle);
    CalcResult (*size)(void* context, CalcResourceHandle handle, uint64_t* size);
    CalcResult (*read_at)(void* context, CalcResourceHandle handle, uint64_t offset,
                          void* destination, size_t capacity, size_t* bytes_read);
    CalcResult (*close)(void* context, CalcResourceHandle handle);
} CalcResourcesApi;

#define CALC_RESOURCES_API_V0_17_SIZE \
    (offsetof(CalcResourcesApi, close) + sizeof(((CalcResourcesApi*)0)->close))

/*
 * Cryptographically secure random bytes introduced provisionally in ABI 0.20.
 * The OS owns the entropy source and must fail closed: implementations must not
 * substitute a deterministic PRNG when the platform source is unavailable.
 * Calls are intentionally bounded so applications can seed their own
 * protocol-specific DRBG without monopolizing a hardware entropy peripheral.
 */
#define CALC_SECURE_RANDOM_MAXIMUM_BYTES 48u

typedef struct CalcSecureRandomApi {
    uint32_t struct_size;
    void* context;
    CalcResult (*fill)(void* context, void* destination, size_t size);
} CalcSecureRandomApi;

#define CALC_SECURE_RANDOM_API_V0_20_SIZE \
    (offsetof(CalcSecureRandomApi, fill) + sizeof(((CalcSecureRandomApi*)0)->fill))

typedef uint64_t CalcCapability;

/* Optional volatile buffered storage. No CPU pointer, execution, DMA or
 * persistence guarantee. One allocation per foreground app, reclaimed on exit.
 * Failed read/write may modify a prefix; never use that allocation again before
 * release. A fresh acquire retries provider initialization after cleanup.
 */
typedef uint64_t CalcBufferedMemoryHandle;
#define CALC_INVALID_BUFFERED_MEMORY_HANDLE UINT64_C(0)
#define CALC_BUFFERED_MEMORY_MAXIMUM_TRANSFER 4096u
#define CALC_BUFFERED_MEMORY_UNAVAILABLE 0u
#define CALC_BUFFERED_MEMORY_PROFILE_REQUIRED 1u
#define CALC_BUFFERED_MEMORY_AVAILABLE 2u
#define CALC_BUFFERED_MEMORY_IN_USE 3u
#define CALC_BUFFERED_MEMORY_UNHEALTHY 4u
#define CALC_BUFFERED_MEMORY_CLEANUP_PENDING 5u
#define CALC_BUFFERED_MEMORY_RESOURCE_BUSY 6u

typedef struct CalcBufferedMemoryInfo {
    uint32_t struct_size;
    uint32_t state;
    uint32_t capacity_bytes;
    uint32_t available_bytes;
    uint32_t maximum_transfer_bytes;
    uint32_t reserved;
} CalcBufferedMemoryInfo;

typedef struct CalcBufferedMemoryAllocation {
    uint32_t struct_size;
    uint32_t reserved;
    CalcBufferedMemoryHandle handle;
    uint32_t capacity_bytes;
    uint32_t reserved2;
} CalcBufferedMemoryAllocation;

typedef struct CalcBufferedMemoryApi {
    uint32_t struct_size;
    void* context;
    CalcResult (*query)(void* context, CalcBufferedMemoryInfo* info);
    CalcResult (*acquire)(void* context, uint32_t minimum_bytes, uint32_t preferred_bytes,
                          CalcBufferedMemoryAllocation* allocation);
    CalcResult (*read)(void* context, CalcBufferedMemoryHandle handle, uint32_t offset,
                       void* destination, uint32_t bytes);
    CalcResult (*write)(void* context, CalcBufferedMemoryHandle handle, uint32_t offset,
                        const void* source, uint32_t bytes);
    CalcResult (*release)(void* context, CalcBufferedMemoryHandle handle);
} CalcBufferedMemoryApi;

#define CALC_BUFFERED_MEMORY_API_V0_21_SIZE \
    (offsetof(CalcBufferedMemoryApi, release) + sizeof(((CalcBufferedMemoryApi*)0)->release))

/* IPv4 bytes are in wire order. UDP never splits or silently truncates a packet.
   One foreground socket, explicit Ethernet route; socket 7 remains OS DHCP. */
#define CALC_UDP_MAX_DATAGRAM 1024u
#define CALC_NETWORK_INTERFACE_ETHERNET 1u
#define CALC_NETWORK_INTERFACE_WIFI 2u
typedef uint32_t CalcUdpHandle;
typedef struct CalcUdpEndpoint { uint8_t address[4]; uint16_t port; uint16_t reserved; } CalcUdpEndpoint;
typedef struct CalcUdpInterface {
    uint32_t struct_size, interface_id, linked, configured;
    uint8_t address[4], mask[4], gateway[4], mac[6];
    uint16_t reserved;
} CalcUdpInterface;
enum CalcNeighborOperation {
    CALC_NEIGHBOR_STOP, CALC_NEIGHBOR_START, CALC_NEIGHBOR_REQUEST, CALC_NEIGHBOR_READ,
    /* Opt in to one-shot DNS-SD queries on this interface. send() accepts
       224.0.0.251:5353; unicast responses arrive on the existing listener. */
    CALC_NEIGHBOR_ENABLE_MDNS
};
typedef struct CalcUdpApi {
    uint32_t struct_size; void* context;
    CalcResult (*query)(void*, uint32_t interface_id, CalcUdpInterface*);
    CalcResult (*open)(void*, uint32_t interface_id, uint16_t local_port, CalcUdpHandle*);
    CalcResult (*send)(void*, CalcUdpHandle, const CalcUdpEndpoint*, const void*, uint32_t bytes);
    CalcResult (*receive)(void*, CalcUdpHandle, CalcUdpEndpoint*, void*, uint32_t capacity, uint32_t* bytes);
    CalcResult (*close)(void*, CalcUdpHandle);
    /* Optional local IPv4 discovery. Start or end a session by passing
       operation 1 or 0. Operation 2 requests one on-link address, operation
       3 reads one observed address/MAC. No raw frame access. */
    CalcResult (*neighbor)(void*, CalcUdpHandle, uint32_t operation, uint8_t address[4], uint8_t mac[6]);
} CalcUdpApi;

/* Full USB keyboard state, six simultaneous usages, standard HID modifier bits.
   Opening explicitly arms output. Disconnect/re-enumeration revokes the session.
   Host USB suspend preserves ownership; permitted remote wake retains ordered
   input. PERMISSION_DENIED on open/send means the host must be woken manually.
   WOULD_BLOCK on open is retryable (wake/initial release still pending).
   WOULD_BLOCK means report was NOT queued. Close/exit discards queued keys and
   sends all-up; a subsequent open waits for that release to complete. */
typedef uint32_t CalcKeyboardOutputHandle;
typedef struct CalcKeyboardReport { uint8_t modifiers, reserved, keys[6]; } CalcKeyboardReport;
typedef struct CalcKeyboardOutputStatus {
    uint32_t struct_size, connected, armed, host_leds;
} CalcKeyboardOutputStatus;
typedef struct CalcKeyboardOutputApi {
    uint32_t struct_size; void* context;
    CalcResult (*status)(void*, CalcKeyboardOutputStatus*);
    CalcResult (*open)(void*, CalcKeyboardOutputHandle*);
    CalcResult (*send)(void*, CalcKeyboardOutputHandle, const CalcKeyboardReport*);
    CalcResult (*close)(void*, CalcKeyboardOutputHandle);
    /* Relative mouse: buttons bits0..4, each delta -127..127. Same output owner. */
    CalcResult (*pointer)(void*, CalcKeyboardOutputHandle, uint32_t buttons, int32_t x, int32_t y, int32_t wheel);
    /* Optional 16-bit HID Consumer usage, zero releases. */
    CalcResult (*consumer)(void*, CalcKeyboardOutputHandle, uint32_t usage);
} CalcKeyboardOutputApi;

/* App-defined BLE peripheral, one central. Arrays are
   copied on entry. Events preserve RX write boundaries; notify never truncates.
   Subscription/connection tokens are independent of a saved HID host. */
#define CALC_BLE_DATA_MAX_PAYLOAD 20u
#define CALC_BLE_GATT_MAX_SERVICES 4u
#define CALC_BLE_GATT_MAX_CHARACTERISTICS 8u
#define CALC_BLE_GATT_MAX_DESCRIPTORS 8u
#define CALC_BLE_GATT_MAX_VALUE 128u
/* UUIDs use canonical, most-significant-byte-first order (including standard
   Bluetooth UUIDs expanded to 128 bits). IDs are zero-based array indices.
   Current generic service supports unpaired Read/Write/Write Command/Notify.
   Unknown properties are rejected; CCCDs are generated and owned by the OS. */
#define CALC_BLE_GATT_READ 2u
#define CALC_BLE_GATT_WRITE_COMMAND 4u
#define CALC_BLE_GATT_WRITE 8u
#define CALC_BLE_GATT_NOTIFY 16u
typedef struct CalcBleGattCharacteristic {
    uint8_t uuid[16];
    uint8_t service, properties;
    uint16_t value_size;
    uint8_t value[CALC_BLE_GATT_MAX_VALUE];
} CalcBleGattCharacteristic;
typedef struct CalcBleGattDescriptor {
    uint8_t uuid[16];
    uint8_t characteristic, reserved;
    uint16_t value_size;
    uint8_t value[CALC_BLE_GATT_MAX_VALUE]; /* immutable, readable descriptor */
} CalcBleGattDescriptor;
typedef struct CalcBleGattProfile {
    uint32_t struct_size;
    uint8_t service_count, characteristic_count, descriptor_count, reserved;
    uint8_t services[CALC_BLE_GATT_MAX_SERVICES][16];
    CalcBleGattCharacteristic characteristics[CALC_BLE_GATT_MAX_CHARACTERISTICS];
    CalcBleGattDescriptor descriptors[CALC_BLE_GATT_MAX_DESCRIPTORS];
} CalcBleGattProfile;
typedef uint32_t CalcBleDataSession;
typedef struct CalcBleDataConfig {
    uint32_t struct_size;
    uint8_t advertising[31], scan_response[31], name[32];
    uint8_t advertising_size, scan_response_size, name_size, reserved;
    uint16_t interval_units, reserved2; /* 0.625 ms units; 160 = 100 ms */
} CalcBleDataConfig;
typedef enum CalcBleDataState {
    CALC_BLE_DATA_CLOSED, CALC_BLE_DATA_IDLE, CALC_BLE_DATA_ADVERTISING,
    CALC_BLE_DATA_CONNECTED, CALC_BLE_DATA_CLOSING, CALC_BLE_DATA_FAILED
} CalcBleDataState;
typedef enum CalcBleDataEventKind {
    CALC_BLE_DATA_CONNECTED_EVENT, CALC_BLE_DATA_DISCONNECTED_EVENT,
    CALC_BLE_DATA_SUBSCRIPTION_EVENT, CALC_BLE_DATA_RECEIVED_EVENT,
    CALC_BLE_DATA_OVERFLOW_EVENT, CALC_BLE_DATA_TRANSPORT_ERROR_EVENT
} CalcBleDataEventKind;
typedef struct CalcBleDataStatus {
    uint32_t struct_size, state, link_token, subscribed; /* characteristic bitmask */
} CalcBleDataStatus;
typedef struct CalcBleDataEvent {
    uint32_t struct_size, kind, link_token, size, characteristic;
    uint8_t data[CALC_BLE_DATA_MAX_PAYLOAD];
} CalcBleDataEvent;
typedef struct CalcBleDataApi {
    uint32_t struct_size; void* context;
    CalcResult (*open)(void*, const CalcBleDataConfig*, const CalcBleGattProfile*, CalcBleDataSession*);
    CalcResult (*configure)(void*, CalcBleDataSession, const CalcBleDataConfig*);
    CalcResult (*advertise)(void*, CalcBleDataSession, uint32_t enabled);
    CalcResult (*status)(void*, CalcBleDataSession, CalcBleDataStatus*);
    CalcResult (*poll_event)(void*, CalcBleDataSession, CalcBleDataEvent*);
    CalcResult (*notify)(void*, CalcBleDataSession, uint32_t link_token, uint32_t characteristic, const void*, uint32_t bytes);
    CalcResult (*set_read_value)(void*, CalcBleDataSession, uint32_t link_token, uint32_t characteristic, const void*, uint32_t bytes);
    CalcResult (*disconnect)(void*, CalcBleDataSession);
    CalcResult (*close)(void*, CalcBleDataSession);
} CalcBleDataApi;

/* ABI 0.25: opaque run-local peer/session tokens. No addresses or bond keys.
 * An app must ask the user to choose a named peer before open; no auto-target.
 * Reports copy synchronously into bounded resident queues. WOULD_BLOCK means
 * not accepted; retain and retry. Close/F10 releases held inputs then disconnects. */
typedef struct CalcBluetoothPeer { uint32_t token; char name[49]; } CalcBluetoothPeer;
typedef struct CalcGamepadReport {
    uint16_t buttons, reserved;
    int16_t x, y, rx, ry;
} CalcGamepadReport;
typedef struct CalcBluetoothHidStatus {
    uint32_t struct_size, state, subscriptions, queued;
} CalcBluetoothHidStatus;
enum { CALC_BT_HID_IDLE, CALC_BT_HID_WAITING, CALC_BT_HID_CONNECTED,
       CALC_BT_HID_CLOSING, CALC_BT_HID_FAILED, CALC_BT_HID_SUSPENDED };
typedef struct CalcBluetoothHidApi {
    uint32_t struct_size; void* context;
    CalcResult (*peer)(void*, uint32_t index, CalcBluetoothPeer*);
    CalcResult (*open)(void*, uint32_t peer, uint32_t* session);
    CalcResult (*status)(void*, uint32_t session, CalcBluetoothHidStatus*);
    CalcResult (*keyboard)(void*, uint32_t session, const CalcKeyboardReport*);
    CalcResult (*pointer)(void*, uint32_t session, uint32_t buttons, int32_t x, int32_t y, int32_t wheel);
    CalcResult (*consumer)(void*, uint32_t session, uint32_t usage);
    CalcResult (*gamepad)(void*, uint32_t session, const CalcGamepadReport*);
    CalcResult (*close)(void*, uint32_t session);
    /* Optional tail. Opaque per-host key for local preferences, stable across
       alias changes and restarts. Never use it as a session or peer token. */
    CalcResult (*preference_key)(void*, uint32_t peer, uint64_t* key);
} CalcBluetoothHidApi;
/* ABI 0.26 BLE central/GATT client. One explicit target, one pending request.
 * Peer tokens are run-local and addresses remain OS-owned. UUIDs are canonical
 * big-endian bytes. Request arguments and events are copied; no app callbacks.
 * A successful request produces zero or more results followed by COMPLETE.
 * ATT status is reported separately from local CalcResult errors. Event overflow
 * is terminal and disconnects, never silently drops received values. */
enum { CALC_BLE_CLIENT_CONNECTING, CALC_BLE_CLIENT_CONNECTED,
       CALC_BLE_CLIENT_CLOSING, CALC_BLE_CLIENT_DISCONNECTED, CALC_BLE_CLIENT_FAILED };
enum { CALC_BLE_CLIENT_LINK, CALC_BLE_CLIENT_SERVICE, CALC_BLE_CLIENT_CHARACTERISTIC,
       CALC_BLE_CLIENT_VALUE, CALC_BLE_CLIENT_NOTIFICATION,
       CALC_BLE_CLIENT_COMPLETE, CALC_BLE_CLIENT_FAULT };
enum { CALC_BLE_CLIENT_SERVICES=1, CALC_BLE_CLIENT_CHARACTERISTICS,
       CALC_BLE_CLIENT_READ, CALC_BLE_CLIENT_WRITE, CALC_BLE_CLIENT_WRITE_COMMAND,
       CALC_BLE_CLIENT_SUBSCRIBE };
#define CALC_BLE_CLIENT_VALUE_BYTES 64u
typedef struct CalcBleClientRequest {
    uint32_t struct_size, operation;
    uint16_t start_handle, value_handle, end_handle, properties;
    uint16_t size, subscription; /* 0 off, 1 notify, 2 indicate */
    uint8_t data[20]; /* default ATT MTU 23 writes; split longer app messages */
} CalcBleClientRequest;
typedef struct CalcBleClientEvent {
    uint32_t struct_size, kind, operation, status;
    uint16_t start_handle, value_handle, end_handle, properties, size, reserved;
    uint8_t uuid[16], data[CALC_BLE_CLIENT_VALUE_BYTES];
} CalcBleClientEvent;
enum { CALC_BLE_PAIR_WAIT, CALC_BLE_PAIR_SAVED=2, CALC_BLE_PAIR_FAILED };
enum { CALC_BLE_RECEIVER_BUTTON_PAIRING=1 };
typedef struct CalcBleClientApi {
    uint32_t struct_size; void* context;
    CalcResult (*scan)(void*, uint32_t enabled);
    CalcResult (*peer)(void*, uint32_t saved, uint32_t index, CalcBluetoothPeer*);
    CalcResult (*open)(void*, uint32_t saved, uint32_t peer, uint32_t* session);
    CalcResult (*status)(void*, uint32_t session, uint32_t* state);
    CalcResult (*request)(void*, uint32_t session, const CalcBleClientRequest*);
    CalcResult (*poll_event)(void*, uint32_t session, CalcBleClientEvent*);
    CalcResult (*close)(void*, uint32_t session);
    /* Button-enrolled receiver bonds have their own peer list (saved=2). */
    CalcResult (*pair_begin)(void*, uint32_t scanned_peer);
    CalcResult (*pair_state)(void*, uint32_t* state);
    uint32_t receiver_pairing_version;
} CalcBleClientApi;
/* Classic RFCOMM serial client. Select a saved, authenticated Classic peer.
 * Channel 1..30 is explicit; 0 discovers the unique standard SPP service.
 * Writes <=512 bytes are copied atomically or WOULD_BLOCK. Reads are a byte
 * stream. Credit flow control pauses the sender while the app is busy. */
typedef struct CalcBluetoothSerialStatus {
    uint32_t struct_size, state, queued, available;
    CalcResult error;
} CalcBluetoothSerialStatus;
enum { CALC_BT_SERIAL_CONNECTING, CALC_BT_SERIAL_CONNECTED, CALC_BT_SERIAL_CLOSING,
       CALC_BT_SERIAL_DISCONNECTED, CALC_BT_SERIAL_FAILED };
typedef struct CalcBluetoothSerialApi {
    uint32_t struct_size; void* context;
    CalcResult (*peer)(void*, uint32_t index, CalcBluetoothPeer*);
    CalcResult (*open)(void*, uint32_t peer, uint32_t channel, uint32_t* session);
    CalcResult (*status)(void*, uint32_t session, CalcBluetoothSerialStatus*);
    CalcResult (*write)(void*, uint32_t session, const void*, uint32_t size);
    CalcResult (*read)(void*, uint32_t session, void*, uint32_t capacity, uint32_t* size);
    CalcResult (*close)(void*, uint32_t session);
} CalcBluetoothSerialApi;
#define CALC_CAPABILITY_BLUETOOTH_SERIAL (UINT64_C(1) << 23u)
/* App-owned external HID input, BLE or Classic, selected from saved peers.
 * Reports are copied in order, <=64 bytes including a Report ID if present.
 * Descriptor reads expose immutable copied/owned data, never a radio pointer.
 * The app interprets usages; opening this service does not inject global keys.
 * Overflow is an explicit terminal fault; exit releases ownership and link. */
enum { CALC_BT_INPUT_CONNECTING, CALC_BT_INPUT_CONNECTED, CALC_BT_INPUT_CLOSING,
       CALC_BT_INPUT_DISCONNECTED, CALC_BT_INPUT_FAILED };
enum { CALC_BT_INPUT_LINK, CALC_BT_INPUT_REPORT, CALC_BT_INPUT_FAULT };
typedef struct CalcBluetoothInputEvent {
    uint32_t struct_size, kind, state;
    CalcResult error;
    uint16_t service, size;
    uint8_t data[64];
} CalcBluetoothInputEvent;
typedef struct CalcBluetoothInputApi {
    uint32_t struct_size; void* context;
    CalcResult (*peer)(void*, uint32_t index, CalcBluetoothPeer*);
    CalcResult (*open)(void*, uint32_t peer, uint32_t* session);
    CalcResult (*poll_event)(void*, uint32_t session, CalcBluetoothInputEvent*);
    CalcResult (*descriptor)(void*, uint32_t session, uint32_t service, uint32_t offset,
                             void*, uint32_t capacity, uint32_t* bytes, uint32_t* total);
    CalcResult (*close)(void*, uint32_t session);
} CalcBluetoothInputApi;
#define CALC_CAPABILITY_BLUETOOTH_INPUT (UINT64_C(1) << 24u)
#define CALC_CAPABILITY_BLE_CLIENT (UINT64_C(1) << 22u)
#define CALC_CAPABILITY_BLUETOOTH_HID (UINT64_C(1) << 21u)
#define CALC_CAPABILITY_BLE_DATA (UINT64_C(1) << 20u)
#define CALC_CAPABILITY_UDP (UINT64_C(1) << 18u)
#define CALC_CAPABILITY_KEYBOARD_OUTPUT (UINT64_C(1) << 19u)
#define CALC_CAPABILITY_CORE (UINT64_C(1) << 0u)
#define CALC_CAPABILITY_DISPLAY (UINT64_C(1) << 1u)
#define CALC_CAPABILITY_INPUT (UINT64_C(1) << 2u)
#define CALC_CAPABILITY_FILES (UINT64_C(1) << 3u)
#define CALC_CAPABILITY_WALL_CLOCK (UINT64_C(1) << 4u)
#define CALC_CAPABILITY_AUDIO (UINT64_C(1) << 5u)
#define CALC_CAPABILITY_NETWORK (UINT64_C(1) << 6u)
#define CALC_CAPABILITY_SHARED_FILES (UINT64_C(1) << 7u)
#define CALC_CAPABILITY_EXTERNAL_MEMORY (UINT64_C(1) << 8u)
#define CALC_CAPABILITY_ACCESSORY_IO (UINT64_C(1) << 9u)
#define CALC_CAPABILITY_INFRARED (UINT64_C(1) << 10u)
#define CALC_CAPABILITY_TCP_STREAM (UINT64_C(1) << 11u)
#define CALC_CAPABILITY_DOCUMENT (UINT64_C(1) << 12u)
#define CALC_CAPABILITY_PRINT (UINT64_C(1) << 13u)
#define CALC_CAPABILITY_RESOURCES (UINT64_C(1) << 14u)
#define CALC_CAPABILITY_NETWORK_IMPORT (UINT64_C(1) << 15u)
#define CALC_CAPABILITY_SECURE_RANDOM (UINT64_C(1) << 16u)
#define CALC_CAPABILITY_BUFFERED_MEMORY (UINT64_C(1) << 17u)

typedef struct CalcApi {
    uint32_t struct_size;
    uint32_t abi_version;
    const CalcCoreApi* core;
    const CalcDisplayApi* display;
    const CalcInputApi* input;
    const CalcFilesApi* files;
    const CalcAudioApi* audio;
    const CalcNetworkExportApi* network;
    const CalcTimeApi* time;
    uint64_t capabilities;
    const CalcSharedFilesApi* shared_files;
    const CalcMemoryApi* memory;
    const CalcAccessoryIoApi* accessory_io;
    const CalcInfraredApi* infrared;
    const CalcTcpStreamApi* tcp_stream;
    const CalcDocumentApi* document;
    const CalcPrintApi* print;
    const CalcResourcesApi* resources;
    const CalcNetworkImportApi* network_import;
    const CalcSecureRandomApi* secure_random;
    const CalcBufferedMemoryApi* buffered_memory;
    const CalcUdpApi* udp;
    const CalcKeyboardOutputApi* keyboard_output;
    const CalcBleDataApi* ble_data;
    const CalcBluetoothHidApi* bluetooth_hid;
    const CalcBleClientApi* ble_client;
    const CalcBluetoothSerialApi* bluetooth_serial;
    const CalcBluetoothInputApi* bluetooth_input;
} CalcApi;

static inline int calc_ble_client_is_available(const CalcApi* a) {
    return a && a->struct_size>=sizeof(CalcApi) && (a->abi_version>>16u)==0 && a->abi_version>=26u &&
        (a->capabilities&CALC_CAPABILITY_BLE_CLIENT) && a->ble_client &&
        a->ble_client->struct_size>=offsetof(CalcBleClientApi,pair_begin) && a->ble_client->scan &&
        a->ble_client->peer && a->ble_client->open && a->ble_client->status &&
        a->ble_client->request && a->ble_client->poll_event && a->ble_client->close;
}
static inline int calc_bluetooth_serial_is_available(const CalcApi* a) {
    return a && a->struct_size>=sizeof(CalcApi) && (a->abi_version>>16u)==0 && a->abi_version>=26u &&
        (a->capabilities&CALC_CAPABILITY_BLUETOOTH_SERIAL) && a->bluetooth_serial &&
        a->bluetooth_serial->struct_size>=sizeof(CalcBluetoothSerialApi) && a->bluetooth_serial->peer &&
        a->bluetooth_serial->open && a->bluetooth_serial->status && a->bluetooth_serial->write &&
        a->bluetooth_serial->read && a->bluetooth_serial->close;
}

static inline int calc_bluetooth_input_is_available(const CalcApi* a) {
    return a && a->struct_size>=sizeof(CalcApi) && (a->abi_version>>16u)==0 && a->abi_version>=26u &&
        (a->capabilities&CALC_CAPABILITY_BLUETOOTH_INPUT) && a->bluetooth_input &&
        a->bluetooth_input->struct_size>=sizeof(CalcBluetoothInputApi) && a->bluetooth_input->peer &&
        a->bluetooth_input->open && a->bluetooth_input->poll_event &&
        a->bluetooth_input->descriptor && a->bluetooth_input->close;
}

static inline int calc_bluetooth_hid_is_available(const CalcApi* a) {
    return a && a->struct_size >= sizeof(CalcApi) && (a->abi_version >> 16u)==0u && a->abi_version >= 26u &&
        (a->capabilities & CALC_CAPABILITY_BLUETOOTH_HID) && a->bluetooth_hid &&
        a->bluetooth_hid->struct_size >= offsetof(CalcBluetoothHidApi, preference_key) &&
        a->bluetooth_hid->peer && a->bluetooth_hid->open && a->bluetooth_hid->status &&
        a->bluetooth_hid->keyboard && a->bluetooth_hid->pointer &&
        a->bluetooth_hid->consumer && a->bluetooth_hid->gamepad && a->bluetooth_hid->close;
}

static inline int calc_ble_data_is_available(const CalcApi* a) {
    return a && a->struct_size >= offsetof(CalcApi, ble_data)+sizeof(a->ble_data) &&
        (a->abi_version >> 16u)==0u && a->abi_version>=24u &&
        (a->capabilities & CALC_CAPABILITY_BLE_DATA) && a->ble_data &&
        a->ble_data->struct_size>=sizeof(CalcBleDataApi) && a->ble_data->open &&
        a->ble_data->configure && a->ble_data->advertise && a->ble_data->status &&
        a->ble_data->poll_event && a->ble_data->notify && a->ble_data->set_read_value &&
        a->ble_data->disconnect && a->ble_data->close;
}

static inline int calc_udp_is_available(const CalcApi* a) {
    return a && a->struct_size >= offsetof(CalcApi, udp)+sizeof(a->udp) &&
        (a->abi_version >> 16u)==0u && a->abi_version>=22u &&
        (a->capabilities & CALC_CAPABILITY_UDP) && a->udp &&
        a->udp->struct_size >= offsetof(CalcUdpApi,neighbor) && a->udp->query &&
        a->udp->open && a->udp->send && a->udp->receive && a->udp->close;
}
static inline int calc_keyboard_output_is_available(const CalcApi* a) {
    return a && a->struct_size >= offsetof(CalcApi, keyboard_output)+sizeof(a->keyboard_output) &&
        (a->abi_version >> 16u)==0u && a->abi_version>=28u &&
        (a->capabilities & CALC_CAPABILITY_KEYBOARD_OUTPUT) && a->keyboard_output &&
        a->keyboard_output->struct_size >= offsetof(CalcKeyboardOutputApi, consumer) &&
        a->keyboard_output->status && a->keyboard_output->open &&
        a->keyboard_output->send && a->keyboard_output->close && a->keyboard_output->pointer;
}

static inline int calc_abi_is_compatible(uint32_t required, uint32_t provided) {
    return (required >> 16u) == (provided >> 16u) &&
           (provided & 0xffffu) >= (required & 0xffffu);
}

static inline int calc_buffered_memory_is_available(const CalcApi* api) {
    const size_t required_size = offsetof(CalcApi, buffered_memory) + sizeof(api->buffered_memory);
    return api != NULL && api->struct_size >= required_size &&
           calc_abi_is_compatible(21u, api->abi_version) && (api->capabilities & CALC_CAPABILITY_BUFFERED_MEMORY) != 0u &&
           api->buffered_memory != NULL &&
           api->buffered_memory->struct_size >= CALC_BUFFERED_MEMORY_API_V0_21_SIZE &&
           api->buffered_memory->query != NULL && api->buffered_memory->acquire != NULL &&
           api->buffered_memory->read != NULL && api->buffered_memory->write != NULL &&
           api->buffered_memory->release != NULL;
}

static inline int calc_api_has_capability(const CalcApi* api, uint64_t capability) {
    const size_t required_size = offsetof(CalcApi, capabilities) + sizeof(api->capabilities);
    return api != NULL && api->struct_size >= required_size &&
           (api->capabilities & capability) == capability;
}

static inline int calc_network_export_is_available(const CalcApi* api) {
    const size_t required_size = offsetof(CalcApi, network) + sizeof(api->network);
    return api != NULL && api->struct_size >= required_size &&
           calc_api_has_capability(api, CALC_CAPABILITY_NETWORK) != 0 &&
           api->network != NULL &&
           api->network->struct_size >= CALC_NETWORK_EXPORT_API_V0_9_SIZE &&
           api->network->request != NULL && api->network->status != NULL &&
           api->network->cancel != NULL && api->network->release != NULL;
}

static inline int calc_network_import_is_available(const CalcApi* api) {
    const size_t required_size = offsetof(CalcApi, network_import) +
                                 sizeof(api->network_import);
    return api != NULL && api->struct_size >= required_size &&
           calc_api_has_capability(api, CALC_CAPABILITY_NETWORK_IMPORT) != 0 &&
           api->network_import != NULL &&
           api->network_import->struct_size >= CALC_NETWORK_IMPORT_API_V0_19_SIZE &&
           api->network_import->request != NULL &&
           api->network_import->status != NULL &&
           api->network_import->cancel != NULL &&
           api->network_import->release != NULL;
}

static inline int calc_accessory_io_is_available(const CalcApi* api) {
    const size_t required_size = offsetof(CalcApi, accessory_io) + sizeof(api->accessory_io);
    return api != NULL && api->struct_size >= required_size &&
           calc_api_has_capability(api, CALC_CAPABILITY_ACCESSORY_IO) != 0 &&
           api->accessory_io != NULL &&
           api->accessory_io->struct_size >= CALC_ACCESSORY_IO_API_V0_11_SIZE &&
           api->accessory_io->endpoint_count != NULL &&
           api->accessory_io->describe_endpoint != NULL &&
           api->accessory_io->acquire != NULL && api->accessory_io->release_lease != NULL &&
           api->accessory_io->request != NULL && api->accessory_io->status != NULL &&
           api->accessory_io->read_result != NULL && api->accessory_io->cancel != NULL &&
           api->accessory_io->release_job != NULL;
}

static inline int calc_accessory_buses_are_available(const CalcApi* api) {
    return calc_accessory_io_is_available(api) != 0 &&
           api->accessory_io->struct_size >= CALC_ACCESSORY_IO_API_V0_18_SIZE &&
           api->accessory_io->query_i2c_limits != NULL &&
           api->accessory_io->i2c_transfer != NULL &&
           api->accessory_io->query_spi_limits != NULL &&
           api->accessory_io->spi_transfer != NULL;
}

static inline int calc_infrared_is_available(const CalcApi* api) {
    const size_t required_size = offsetof(CalcApi, infrared) + sizeof(api->infrared);
    return api != NULL && api->struct_size >= required_size &&
           calc_api_has_capability(api, CALC_CAPABILITY_INFRARED) != 0 &&
           api->infrared != NULL && api->infrared->struct_size >= CALC_INFRARED_API_V0_11_SIZE &&
           api->infrared->query_limits != NULL && api->infrared->request_transmit != NULL &&
           api->infrared->request_capture != NULL && api->infrared->status != NULL &&
           api->infrared->read_capture != NULL && api->infrared->cancel != NULL &&
           api->infrared->release != NULL;
}

static inline int calc_tcp_stream_is_available(const CalcApi* api) {
    const size_t required_size = offsetof(CalcApi, tcp_stream) + sizeof(api->tcp_stream);
    return api != NULL && api->struct_size >= required_size &&
           calc_api_has_capability(api, CALC_CAPABILITY_TCP_STREAM) != 0 &&
           api->tcp_stream != NULL &&
           api->tcp_stream->struct_size >= CALC_TCP_STREAM_API_V0_12_SIZE &&
           api->tcp_stream->open != NULL && api->tcp_stream->status != NULL &&
           api->tcp_stream->write != NULL && api->tcp_stream->read != NULL &&
           api->tcp_stream->close != NULL;
}

static inline int calc_document_is_available(const CalcApi* api) {
    const size_t required_size = offsetof(CalcApi, document) + sizeof(api->document);
    return api != NULL && api->struct_size >= required_size &&
           calc_api_has_capability(api, CALC_CAPABILITY_DOCUMENT) != 0 &&
           api->document != NULL &&
           api->document->struct_size >= CALC_DOCUMENT_API_V0_13_SIZE &&
           api->document->begin_file != NULL && api->document->begin_page != NULL &&
           api->document->fill_rectangle != NULL &&
           api->document->stroke_rectangle != NULL &&
           api->document->draw_line != NULL && api->document->draw_text != NULL &&
           api->document->end_page != NULL && api->document->finish != NULL &&
           api->document->cancel != NULL;
}

static inline int calc_print_is_available(const CalcApi* api) {
    const size_t required_size = offsetof(CalcApi, print) + sizeof(api->print);
    return api != NULL && api->struct_size >= required_size &&
           calc_api_has_capability(api, CALC_CAPABILITY_PRINT) != 0 &&
           api->print != NULL && api->print->struct_size >= CALC_PRINT_API_V0_14_SIZE &&
           api->print->begin_default != NULL && api->print->begin_page != NULL &&
           api->print->fill_rectangle != NULL &&
           api->print->stroke_rectangle != NULL &&
           api->print->draw_line != NULL && api->print->draw_text != NULL &&
           api->print->end_page != NULL && api->print->submit != NULL &&
           api->print->cancel_document != NULL && api->print->status != NULL &&
           api->print->cancel_job != NULL && api->print->release_job != NULL;
}

static inline int calc_resources_is_available(const CalcApi* api) {
    const size_t required_size = offsetof(CalcApi, resources) + sizeof(api->resources);
    return api != NULL && api->struct_size >= required_size &&
           calc_api_has_capability(api, CALC_CAPABILITY_RESOURCES) != 0 &&
           api->resources != NULL &&
           api->resources->struct_size >= CALC_RESOURCES_API_V0_17_SIZE &&
           api->resources->open != NULL && api->resources->size != NULL &&
           api->resources->read_at != NULL && api->resources->close != NULL;
}

static inline int calc_secure_random_is_available(const CalcApi* api) {
    const size_t required_size = offsetof(CalcApi, secure_random) +
                                 sizeof(api->secure_random);
    return api != NULL && api->struct_size >= required_size &&
           calc_api_has_capability(api, CALC_CAPABILITY_SECURE_RANDOM) != 0 &&
           api->secure_random != NULL &&
           api->secure_random->struct_size >= CALC_SECURE_RANDOM_API_V0_20_SIZE &&
           api->secure_random->fill != NULL;
}

typedef enum CalcLaunchFlags {
    CALC_LAUNCH_FLAG_NONE = 0,
    CALC_LAUNCH_FLAG_AUTOMATED_TEST = 1u << 0u
} CalcLaunchFlags;

typedef struct CalcLaunchInfo {
    uint32_t struct_size;
    uint32_t flags;
    const uint8_t* application_id;
    const char* data_path;
    size_t data_path_length;
} CalcLaunchInfo;

typedef CalcResult (*CalcApplicationMain)(const CalcApi* api, const CalcLaunchInfo* launch_info);

/* Every application exports this exact C symbol. */
CALC_APP_EXPORT CalcResult calc_main(const CalcApi* api, const CalcLaunchInfo* launch_info);

#ifdef __cplusplus
}
#endif

#endif
