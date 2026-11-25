#include <calc/ble_example_profile.hpp>
#include <btstack.h>
#include "app/bluetooth.hpp"
#include "app/bluetooth_hid_transport.hpp"
#include "app/bluetooth_data_transport.hpp"
#include "hid_lab.hpp"

#include <pico/cyw43_arch.h>
#include <pico/stdlib.h>

#include <array>
#include <cstdint>
#include <cstring>
#include <cstdio>

namespace {

btstack_packet_callback_registration_t hci_events{};
bool ready{};
std::array<char, 128U> command{};
std::size_t command_size{};
bool command_overflow{};
calc::app::bluetooth::Manager manager;
calc::app::bluetooth::HidTransport selected_hid(manager);
calc::app::bluetooth::DataTransport data_server(manager);
std::uint32_t data_session{};
calc::bluetooth::SessionHandle selected_hid_session{};
bool managed{};
bool keyboard_mode{};
bool keyboard_initialized{};

std::array<std::uint8_t, 18U> advertising_data{
    0x02U, BLUETOOTH_DATA_TYPE_FLAGS, 0x06U,
    0x0eU, BLUETOOTH_DATA_TYPE_COMPLETE_LOCAL_NAME,
    'P', 'i', 'c', 'o', 'O', 'S', ' ', 'B', 'T', ' ', 'L', 'a', 'b'
};

void enable_discovery() {
    bd_addr_t address{};
    gap_local_bd_addr(address);
    std::printf("BTLAB|ADDRESS|%s\n", bd_addr_to_str(address));

    gap_set_local_name("PicoOS BT Lab 00:00:00:00:00:00");
    gap_set_class_of_device(0x002580U); // Peripheral/keyboard-style lab identity.
    gap_discoverable_control(1);
    gap_connectable_control(1);

    bd_addr_t no_direct_address{};
    gap_advertisements_set_params(0x00a0U, 0x00a0U, 0U, 0U,
                                  no_direct_address, 0x07U, 0x00U);
    gap_advertisements_set_data(
        static_cast<std::uint8_t>(advertising_data.size()),
        advertising_data.data());
    gap_advertisements_enable(1);
    ready = true;
    std::printf(
        "BTLAB|READY|PASS|classic=discoverable ble=advertising "
        "bonds=flash@0x00170000+0x2000\n");
}

void packet_handler(std::uint8_t packet_type, std::uint16_t,
                    std::uint8_t* packet, std::uint16_t) {
    if (packet_type != HCI_EVENT_PACKET) return;
    const std::uint8_t event = hci_event_packet_get_type(packet);
    if (event == BTSTACK_EVENT_STATE) {
        const std::uint8_t state = btstack_event_state_get_state(packet);
        std::printf("BTLAB|STATE|%u\n", static_cast<unsigned>(state));
        if (state == HCI_STATE_WORKING) enable_discovery();
    } else if (event == HCI_EVENT_DISCONNECTION_COMPLETE) {
        std::printf("BTLAB|DISCONNECT|reason=%u\n",
                    static_cast<unsigned>(
                        hci_event_disconnection_complete_get_reason(packet)));
    }
}

void report_hello() {
    std::printf(
        "BTLAB|HELLO|PASS|ready=%u classic=discoverable ble=advertising "
        "bonds=flash@0x00170000+0x2000\n",
        ready ? 1U : 0U);
}

bool parse_hex(const char* hex,std::span<std::uint8_t> out,std::size_t& size) {
    const auto length=std::strlen(hex);size=0;
    if(length>out.size()*2 || length%2!=0)return false;
    auto digit=[](char c)->int{if(c>='0'&&c<='9')return c-'0';if(c>='A'&&c<='F')return c-'A'+10;if(c>='a'&&c<='f')return c-'a'+10;return -1;};
    for(std::size_t i=0;i<length/2;++i){const auto hi=digit(hex[i*2]),lo=digit(hex[i*2+1]);if(hi<0||lo<0)return false;out[i]=static_cast<std::uint8_t>(hi*16+lo);}
    size=length/2;return true;
}

void manager_command() {
    using Manager = calc::app::bluetooth::Manager;
    const Manager::Lock lock(manager);
    if (std::strcmp(command.data(), "DATAOPEN") == 0) {
        std::uint32_t opened{};
        const auto result=data_server.open(calc::bluetooth::data::example_advertising(),calc::bluetooth::data::example_profile(),opened);
        if(result==calc::bluetooth::data::Result::ok)data_session=opened;
        std::printf("BTLAB|DATAOPEN|result=%u session=%lu\n",static_cast<unsigned>(result),static_cast<unsigned long>(opened));
    } else if (std::strcmp(command.data(), "DATASTART") == 0 || std::strcmp(command.data(), "DATASTOP") == 0) {
        const auto result=data_server.advertise(data_session,std::strcmp(command.data(),"DATASTART")==0);
        std::printf("BTLAB|DATAADVERTISING|result=%u\n",static_cast<unsigned>(result));
    } else if (std::strcmp(command.data(), "DATASTATUS") == 0) {
        const auto& s=data_server.state();
        std::printf("BTLAB|DATASTATUS|state=%u session=%lu link=%lu subscribed=%u\n",
            static_cast<unsigned>(s.state()),static_cast<unsigned long>(s.session()),
            static_cast<unsigned long>(s.link()),s.subscribed()?1U:0U);
    } else if (std::strcmp(command.data(), "DATAPOLL") == 0) {
        calc::bluetooth::data::Event event{};
        const auto result=data_server.event(data_session,event);
        std::printf("BTLAB|DATAEVENT|result=%u kind=%u link=%lu bytes=%u hex=",static_cast<unsigned>(result),
            static_cast<unsigned>(event.kind),static_cast<unsigned long>(event.link),event.value.size);
        for(unsigned i=0;i<event.value.size;++i)std::printf("%02X",event.value.bytes[i]);
        std::printf("\n");
    } else if (std::strncmp(command.data(),"DATAADV ",8)==0 || std::strncmp(command.data(),"DATASCAN ",9)==0 ||
               std::strncmp(command.data(),"DATANAME ",9)==0 || std::strncmp(command.data(),"DATAINTERVAL ",13)==0) {
        auto config=data_server.state().advertising();bool valid=false;
        if(std::strncmp(command.data(),"DATAINTERVAL ",13)==0){unsigned value{};char extra{};
            valid=std::sscanf(command.data()+13,"%u %c",&value,&extra)==1 && value<=16384;
            if(valid)config.interval_units=static_cast<std::uint16_t>(value);
        }else if(std::strncmp(command.data(),"DATANAME ",9)==0){const auto length=std::strlen(command.data()+9);
            valid=length>0 && length<config.name.size();
            if(valid){config.name.fill(0);std::memcpy(config.name.data(),command.data()+9,length);config.name_size=static_cast<std::uint8_t>(length);}
        }else {const bool scan=command[4]=='S';std::size_t size{};
            valid=parse_hex(command.data()+(scan?9:8),scan?std::span(config.response):std::span(config.data),size);
            if(valid){if(scan)config.response_size=static_cast<std::uint8_t>(size);else config.data_size=static_cast<std::uint8_t>(size);}
        }
        const auto result=valid?data_server.configure(data_session,config):calc::bluetooth::data::Result::invalid;
        std::printf("BTLAB|DATACONFIG|result=%u\n",static_cast<unsigned>(result));
    } else if (std::strncmp(command.data(), "DATASEND ",9)==0 || std::strncmp(command.data(),"DATAVALUE ",10)==0) {
        const bool value=command[4]=='V';const char* hex=command.data()+(value?10:9);
        std::array<std::uint8_t,20> bytes{};std::size_t length{};
        const bool valid=parse_hex(hex,bytes,length);
        auto result=calc::bluetooth::data::Result::invalid;
        if(valid){const auto payload=std::span(bytes).first(length);const auto link=data_server.state().link();
            result=value?data_server.set_value(data_session,link,1,payload):data_server.notify(data_session,link,1,payload);}
        std::printf("BTLAB|DATATX|result=%u\n",static_cast<unsigned>(result));
    } else if (std::strcmp(command.data(),"DATADISCONNECT")==0) {
        data_server.disconnect(data_session);std::printf("BTLAB|DATADISCONNECT|REQUESTED\n");
    } else if (std::strcmp(command.data(),"DATACLOSE")==0) {
        data_server.close(data_session);data_session=0;std::printf("BTLAB|DATACLOSE|REQUESTED\n");
    } else if (std::strcmp(command.data(), "MANAGER") == 0) {
        std::printf("BTLAB|MANAGER|%s\n", calc::app::bluetooth::status_text(manager.status()));
    } else if (std::strcmp(command.data(), "HIDINIT") == 0) {
        std::printf("BTLAB|HIDINIT|%s\n",selected_hid.initialize() ? "PASS" : "FAIL");
    } else if (std::strcmp(command.data(), "HIDPAIR") == 0) {
        std::printf("BTLAB|HIDPAIR|%s\n",selected_hid.initialize() && manager.pair_new_host() ? "PASS" : "FAIL");
    } else if (std::strncmp(command.data(), "HIDHOST ", 8U) == 0) {
        unsigned index{},generation{};char extra{};
        const bool parsed=std::sscanf(command.data()+8,"%u %u %c",&index,&generation,&extra)==2;
        const auto* peer=parsed ? manager.model().saved_peer_at(index) : nullptr;
        calc::bluetooth::SessionHandle chosen{};
        const bool started=peer && peer->handle.generation==generation &&
            selected_hid.select(peer->handle,chosen)==calc::bluetooth::Result::ok;
        if(started)selected_hid_session=chosen;
        std::printf("BTLAB|HIDHOST|%s\n",started ? "PASS" : "FAIL");
    } else if (std::strcmp(command.data(), "HIDCLOSE") == 0) {
        selected_hid.close(selected_hid_session);selected_hid_session={};
        std::printf("BTLAB|HIDCLOSE|REQUESTED\n");
    } else if (std::strcmp(command.data(), "HIDKEY") == 0) {
        // Explicit operator test only. Never send an ordinary printable key.
        auto result=selected_hid.keyboard(selected_hid_session,{0U,{0x73U}}); // F24
        if(result==calc::bluetooth::hid::Result::ok) {
            result=selected_hid.keyboard(selected_hid_session,{});
            if(result!=calc::bluetooth::hid::Result::ok)selected_hid.close(selected_hid_session);
        }
        std::printf("BTLAB|HIDKEY|result=%u\n",static_cast<unsigned>(result));
    } else if (std::strcmp(command.data(), "SCAN") == 0) {
        std::printf("BTLAB|SCAN|%s\n", manager.start_scan() ? "PASS" : "FAIL");
    } else if (std::strcmp(command.data(), "STATUS") == 0) {
        const auto& model = manager.model();
        std::printf("BTLAB|STATUS|%s|activity=%u rows=%u saved=%u\n",
                    calc::app::bluetooth::status_text(manager.status()),
                    static_cast<unsigned>(manager.activity()),
                    static_cast<unsigned>(model.scan_count()),
                    static_cast<unsigned>(model.saved_count()));
        for (std::size_t index = 0U; index < model.scan_count(); ++index) {
            const auto* row = model.scan_row_at(index);
            std::printf("BTLAB|ROW|%u|%u|%u|%s\n", static_cast<unsigned>(index),
                         static_cast<unsigned>(row->transports),
                         static_cast<unsigned>(row->handle.generation), row->name.data());
        }
        for (std::size_t index = 0U; index < model.saved_count(); ++index) {
            const auto name = model.saved_peer_at(index)->display_name();
            std::printf("BTLAB|SAVED|%u|generation=%u|%.*s\n", static_cast<unsigned>(index),
                        static_cast<unsigned>(model.saved_peer_at(index)->handle.generation),
                        static_cast<int>(name.size()), name.data());
        }
        if (manager.activity() == Manager::Activity::confirm_code)
            std::printf("BTLAB|COMPARE|%06u\n", static_cast<unsigned>(manager.passkey()));
    } else if (std::strcmp(command.data(), "YES") == 0) {
        std::printf("BTLAB|YES|%s\n", manager.confirm() ? "PASS" : "FAIL");
    } else if (std::strcmp(command.data(), "CANCEL") == 0) {
        manager.cancel();
        std::printf("BTLAB|CANCEL|PASS\n");
    } else if (std::strncmp(command.data(), "PAIR ", 5U) == 0) {
        unsigned position{}, generation{};
        const bool parsed = std::sscanf(command.data() + 5U, "%u %u", &position, &generation) == 2;
        const auto* row = parsed ? manager.model().scan_row_at(position) : nullptr;
        const bool started = row != nullptr && row->handle.generation == generation &&
                             manager.pair(row->handle);
        std::printf("BTLAB|PAIR|%s\n", started ? "PASS" : "FAIL");
    } else if (std::strncmp(command.data(), "ALIAS ", 6U) == 0) {
        auto& model = manager.model();
        const auto peer = model.pending_alias_prompt();
        const bool saved = peer && command[6] != '\0' &&
                           model.set_peer_alias(peer, command.data() + 6U) ==
                               calc::bluetooth::Result::ok && manager.persist_alias(peer);
        std::printf("BTLAB|ALIAS|%s\n", saved ? "PASS" : "FAIL");
    } else {
        std::printf("BTLAB|COMMAND|FAIL|unknown\n");
    }
}

void poll_usb_commands() {
    int input{};
    while ((input = getchar_timeout_us(0U)) != PICO_ERROR_TIMEOUT) {
        if (input == '\r' || input == '\n') {
            if (command_overflow) {
                command_overflow = false;
                command_size = 0U;
                continue;
            }
            if (command_size != 0U) {
                command[command_size] = '\0';
                if (keyboard_mode && keyboard_initialized) {
                    picoos::hid_lab::command({command.data(), command_size});
                } else if (managed) {
                    manager_command();
                } else if (std::strcmp(command.data(), "KEYBOARD") == 0 && !ready) {
                    keyboard_mode = true;
                } else if (std::strcmp(command.data(), "MANAGER") == 0 && !ready) {
                    managed = true;
                } else if (std::strcmp(command.data(), "HELLO") == 0) {
                    report_hello();
                } else {
                    std::printf("BTLAB|COMMAND|FAIL|unknown\n");
                }
                command_size = 0U;
            }
            continue;
        }
        if (command_overflow || input < 0x20 || input > 0x7e) continue;
        if (command_size + 1U < command.size()) {
            command[command_size++] = static_cast<char>(input);
        } else {
            command_size = 0U;
            command_overflow = true;
            std::printf("BTLAB|COMMAND|FAIL|too-long\n");
        }
    }
}

} // namespace

int main() {
    stdio_init_all();
    sleep_ms(1500U);
    std::printf("BTLAB|BOOT|board=%s classic=1 ble=1\n", PICO_BOARD);

    const int radio = cyw43_arch_init();
    if (radio != 0) {
        std::printf("BTLAB|READY|FAIL|cyw43=%d\n", radio);
        while (true) tight_loop_contents();
    }
    // The serial operator can select the resident manager before the legacy
    // discoverability test starts. Both modes share exclusive BTstack ownership.
    for (unsigned tick = 0; tick < 500U && !managed && !keyboard_mode; ++tick) {
        poll_usb_commands();
        sleep_ms(10U);
    }
    if (managed) {
        const bool initialized = manager.initialize(true, true);
        std::printf("BTLAB|MANAGER|%s\n", initialized ? "PASS" : "FAIL");
        while (true) {
            manager.poll();
            selected_hid.poll();
            data_server.poll();
            poll_usb_commands();
            sleep_ms(10U);
        }
    }
    if (keyboard_mode) {
        picoos::hid_lab::initialize();
        keyboard_initialized = true;
        while (true) {
            picoos::hid_lab::poll();
            poll_usb_commands();
            sleep_ms(10U);
        }
    }

    l2cap_init();
    sm_init();
    sm_set_io_capabilities(IO_CAPABILITY_DISPLAY_YES_NO);
    sm_set_authentication_requirements(
        SM_AUTHREQ_SECURE_CONNECTION | SM_AUTHREQ_BONDING);

    hci_events.callback = packet_handler;
    hci_add_event_handler(&hci_events);
    hci_power_control(HCI_POWER_ON);

    while (true) {
        if (ready) cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN, 1);
        poll_usb_commands();
        sleep_ms(10U);
    }
}
