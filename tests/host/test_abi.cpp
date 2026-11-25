#include <calc/api.h>

#include <cstddef>
#include <cstdlib>
#include <iostream>

namespace {

void require(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

}  // namespace

int main() {
    require(CALC_OK == 0 && CALC_ERROR_INVALID_ARGUMENT == -1 &&
                CALC_ERROR_UNSUPPORTED == -2 && CALC_ERROR_IO == -3 &&
                CALC_ERROR_OUT_OF_MEMORY == -4 && CALC_ERROR_INCOMPATIBLE_ABI == -5 &&
                CALC_ERROR_WOULD_BLOCK == -6 && CALC_ERROR_EXIT_REQUESTED == -7 &&
                CALC_ERROR_NOT_FOUND == -8 && CALC_ERROR_ALREADY_EXISTS == -9 &&
                CALC_ERROR_PERMISSION_DENIED == -10 && CALC_ERROR_NO_SPACE == -11 &&
                CALC_ERROR_INVALID_STATE == -12 && CALC_ERROR_RESOURCE_BUSY == -13 &&
                CALC_ERROR_PROFILE_RESTRICTION == -14 && CALC_ERROR_TIMEOUT == -15 &&
                CALC_ERROR_CANCELLED == -16,
            "public result numbers remain stable");
    require(calc_abi_is_compatible(CALC_ABI_VERSION, CALC_ABI_VERSION),
            "same ABI is compatible");
    require(CALC_KEY_MENU == 7 && CALC_KEY_FUNCTION_2 == 11 &&
                CALC_KEY_FUNCTION_10 == 19 && CALC_KEY_ALT == 20 &&
                CALC_KEY_BACKSPACE == 21,
            "key values remain stable and F1 keeps the menu alias");
    require(calc_abi_is_compatible((0U << 16U) | 2U, CALC_ABI_VERSION),
            "newer minor provides older minor");
    require(!calc_abi_is_compatible(CALC_ABI_VERSION, (0U << 16U) | 2U),
            "older minor cannot provide newer minor");
    require(!calc_abi_is_compatible(CALC_ABI_VERSION, (1U << 16U) | 99U),
            "different major is incompatible");

    CalcApi api{};
    api.struct_size = static_cast<std::uint32_t>(offsetof(CalcApi, capabilities));
    api.capabilities = CALC_CAPABILITY_CORE | CALC_CAPABILITY_FILES;
    require(!calc_api_has_capability(&api, CALC_CAPABILITY_CORE),
            "old shorter table does not expose appended capability bits");
    api.struct_size = sizeof(CalcApi);
    require(calc_api_has_capability(&api, CALC_CAPABILITY_CORE | CALC_CAPABILITY_FILES),
            "all requested capabilities must be present");
    require(!calc_api_has_capability(&api, CALC_CAPABILITY_NETWORK),
            "absent capability remains absent");

    require(offsetof(CalcApi, core) < offsetof(CalcApi, display) &&
                offsetof(CalcApi, display) < offsetof(CalcApi, input) &&
                offsetof(CalcApi, input) < offsetof(CalcApi, files) &&
                offsetof(CalcApi, files) < offsetof(CalcApi, time) &&
                offsetof(CalcApi, time) < offsetof(CalcApi, capabilities) &&
                offsetof(CalcApi, capabilities) < offsetof(CalcApi, shared_files),
            "ABI fields remain append-only");
    require(offsetof(CalcApi, shared_files) < offsetof(CalcApi, memory),
            "external memory table is appended after ABI 0.7 fields");
    require(offsetof(CalcApi, memory) < offsetof(CalcApi, accessory_io) &&
                offsetof(CalcApi, accessory_io) < offsetof(CalcApi, infrared) &&
                offsetof(CalcApi, infrared) < offsetof(CalcApi, tcp_stream) &&
                offsetof(CalcApi, tcp_stream) < offsetof(CalcApi, document) &&
                offsetof(CalcApi, document) < offsetof(CalcApi, print) &&
                offsetof(CalcApi, print) < offsetof(CalcApi, resources) &&
                offsetof(CalcApi, resources) < offsetof(CalcApi, network_import) &&
                offsetof(CalcApi, network_import) < offsetof(CalcApi, secure_random) &&
                offsetof(CalcApi, secure_random) < offsetof(CalcApi, buffered_memory),
            "current service table layout");
    require(sizeof(CalcBufferedMemoryInfo)==24U && sizeof(CalcBufferedMemoryAllocation)==24U &&
            offsetof(CalcBufferedMemoryAllocation,handle)==8U &&
            offsetof(CalcBufferedMemoryAllocation,capacity_bytes)==16U,
            "buffered memory records have explicit fixed-width layout");
    require(CALC_NETWORK_EXPORT_CONNECTING == 1 &&
                CALC_NETWORK_EXPORT_CANCELLED == 6 &&
                CALC_INVALID_NETWORK_EXPORT_HANDLE == 0U,
            "network export state and handle values remain stable");
    require(sizeof(CalcNetworkExportStatus) == 32U,
            "network export status layout remains fixed-width");
    require(CALC_NETWORK_IMPORT_CONNECTING == 1 &&
                CALC_NETWORK_IMPORT_CANCELLED == 6 &&
                CALC_INVALID_NETWORK_IMPORT_HANDLE == 0U &&
                offsetof(CalcNetworkImportStatus, local_path) == 32U &&
                sizeof(((CalcNetworkImportStatus*)0)->local_path) ==
                    CALC_NETWORK_IMPORT_LOCAL_PATH_CAPACITY,
            "network import state, handle, and bounded result path remain stable");
    CalcNetworkExportApi network{};
    network.struct_size = sizeof(network);
    api.network = &network;
    api.capabilities |= CALC_CAPABILITY_NETWORK;
    require(!calc_network_export_is_available(&api),
            "network capability requires a complete callable table");
    CalcNetworkImportApi network_import{};
    network_import.struct_size = sizeof(network_import);
    api.network_import = &network_import;
    api.capabilities |= CALC_CAPABILITY_NETWORK_IMPORT;
    require(!calc_network_import_is_available(&api),
            "network import capability requires a complete callable table");
    api.capabilities |= CALC_CAPABILITY_ACCESSORY_IO | CALC_CAPABILITY_INFRARED;
    require(!calc_accessory_io_is_available(&api) && !calc_infrared_is_available(&api),
            "new capability bits also require complete callable tables");
    CalcAccessoryIoApi accessory{};
    accessory.struct_size = CALC_ACCESSORY_IO_API_V0_11_SIZE;
    api.accessory_io = &accessory;
    require(!calc_accessory_buses_are_available(&api),
            "ABI 0.11 accessory tables do not imply typed buses");
    require(sizeof(CalcAccessoryI2cLimits) == 32U && sizeof(CalcAccessorySpiLimits) == 32U,
            "typed bus limit records remain fixed-width");
    require(CALC_TCP_STREAM_CONNECTING == 1 && CALC_TCP_STREAM_FAILED == 4 &&
                CALC_INVALID_TCP_STREAM_HANDLE == 0U &&
                sizeof(CalcTcpStreamStatus) == 32U,
            "TCP stream state, handle, and status layout remain stable");
    CalcTcpStreamApi tcp_stream{};
    tcp_stream.struct_size = sizeof(tcp_stream);
    api.tcp_stream = &tcp_stream;
    api.capabilities |= CALC_CAPABILITY_TCP_STREAM;
    require(!calc_tcp_stream_is_available(&api),
            "TCP capability requires a complete callable table");
    CalcDocumentApi document{};
    document.struct_size = sizeof(document);
    api.document = &document;
    api.capabilities |= CALC_CAPABILITY_DOCUMENT;
    require(CALC_DOCUMENT_FORMAT_PDF == 1 && CALC_INVALID_DOCUMENT_HANDLE == 0U &&
                sizeof(CalcDocumentPage) == 16U &&
                !calc_document_is_available(&api),
            "document capability requires the complete ABI 0.13 table");
    CalcPrintApi print{};
    print.struct_size = sizeof(print);
    api.print = &print;
    api.capabilities |= CALC_CAPABILITY_PRINT;
    require(CALC_PRINT_JOB_CONNECTING == 1 && CALC_PRINT_JOB_CANCELLED == 5 &&
                CALC_INVALID_PRINT_HANDLE == 0U && CALC_INVALID_PRINT_JOB_HANDLE == 0U &&
                sizeof(CalcPrintRequest) == 16U && sizeof(CalcPrintJobStatus) == 32U &&
                !calc_print_is_available(&api),
            "print capability requires the complete ABI 0.14 table");
    CalcSecureRandomApi secure_random{};
    secure_random.struct_size = sizeof(secure_random);
    api.secure_random = &secure_random;
    api.capabilities |= CALC_CAPABILITY_SECURE_RANDOM;
    require(CALC_SECURE_RANDOM_MAXIMUM_BYTES == 48U &&
                !calc_secure_random_is_available(&api),
            "secure-random capability requires the complete ABI 0.20 table");
    require(sizeof(CalcKeyboardReport)==8 && sizeof(CalcUdpEndpoint)==8,"fixed wire-report/endpoint ABI layouts");
    CalcUdpApi udp{};udp.struct_size=sizeof(udp);api.udp=&udp;
    CalcKeyboardOutputApi keyboard{};keyboard.struct_size=sizeof(keyboard);api.keyboard_output=&keyboard;
    api.capabilities|=CALC_CAPABILITY_UDP|CALC_CAPABILITY_KEYBOARD_OUTPUT;api.abi_version=CALC_ABI_VERSION;
    require(!calc_udp_is_available(&api) && !calc_keyboard_output_is_available(&api),"new services reject incomplete callback tables");
    keyboard.status=[](void*,CalcKeyboardOutputStatus*)->CalcResult{return CALC_OK;};
    keyboard.open=[](void*,CalcKeyboardOutputHandle*)->CalcResult{return CALC_OK;};
    keyboard.send=[](void*,CalcKeyboardOutputHandle,const CalcKeyboardReport*)->CalcResult{return CALC_OK;};
    keyboard.close=[](void*,CalcKeyboardOutputHandle)->CalcResult{return CALC_OK;};
    require(!calc_keyboard_output_is_available(&api),"pointer callback is required by ABI0.28");
    keyboard.pointer=[](void*,CalcKeyboardOutputHandle,uint32_t,int32_t,int32_t,int32_t)->CalcResult{return CALC_OK;};
    require(calc_keyboard_output_is_available(&api),"complete keyboard/pointer table available");
    api.abi_version=27;
    require(!calc_keyboard_output_is_available(&api),"old ABI cannot expose new keyboard/pointer contract");
    api.abi_version=CALC_ABI_VERSION;
    api.struct_size=offsetof(CalcApi,udp);
    require(!calc_udp_is_available(&api) && !calc_keyboard_output_is_available(&api),"short tables cannot expose appended services");
    std::cout << "ABI compatibility tests passed\n";
    return 0;
}
