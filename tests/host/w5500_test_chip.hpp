#pragma once
#include <calc/w5500.hpp>
#include <algorithm>
#include <array>
#include <vector>
namespace calc::test {
constexpr std::uint8_t socket_register_block = 1U;
constexpr std::uint8_t socket_tx_block = 2U;
constexpr std::uint8_t socket_rx_block = 3U;
constexpr std::uint16_t mode_register = 0x0000U;
constexpr std::uint16_t phy_register = 0x002eU;
constexpr std::uint16_t version_register = 0x0039U;
constexpr std::uint16_t socket_command_register = 0x0001U;
constexpr std::uint16_t socket_interrupt_register = 0x0002U;
constexpr std::uint16_t socket_status_register = 0x0003U;
constexpr std::uint16_t socket_tx_free_register = 0x0020U;
constexpr std::uint16_t socket_tx_write_register = 0x0024U;
constexpr std::uint16_t socket_rx_size_register = 0x0026U;
constexpr std::uint16_t socket_rx_read_register = 0x0028U;

class FakeW5500 final {
public:
    std::vector<std::uint8_t> phy_writes;
    FakeW5500() {
        for (auto& block : blocks_) block.resize(65'536U);
        blocks_[0U][version_register] = calc::network::w5500::chip_version;
        blocks_[0U][phy_register] = 0x01U;
        blocks_[socket_register_block][socket_status_register] = 0x00U;
        set_u16(socket_register_block, socket_tx_free_register,
                static_cast<std::uint16_t>(calc::network::w5500::socket_buffer_bytes));
    }

    [[nodiscard]] calc::network::w5500::SpiTransport transport() {
        return {this, begin_callback, transfer_callback, end_callback,
                abort_callback};
    }

    void set_link(const bool linked) {
        blocks_[0U][phy_register] = linked ? 0x01U : 0x00U;
    }
    void inject_common_register(std::uint16_t address,std::uint8_t value) {
        blocks_[0U][address]=value;
    }

    void establish() {
        blocks_[socket_register_block][socket_status_register] = 0x17U;
        blocks_[socket_register_block][socket_interrupt_register] |= 0x01U;
    }

    void peer_close() {
        blocks_[socket_register_block][socket_status_register] = 0x1cU;
        blocks_[socket_register_block][socket_interrupt_register] |= 0x02U;
    }

    void supply_rx(const std::span<const std::uint8_t> bytes,
                   const std::uint16_t pointer = 0U) {
        set_u16(socket_register_block, socket_rx_read_register, pointer);
        acknowledged_rx_pointer_ = pointer;
        for (std::size_t index = 0U; index < bytes.size(); ++index) {
            const std::size_t offset =
                (static_cast<std::size_t>(pointer) + index) & (calc::network::w5500::socket_buffer_bytes-1U);
            blocks_[socket_rx_block][offset] = bytes[index];
        }
        set_u16(socket_register_block, socket_rx_size_register,
                static_cast<std::uint16_t>(bytes.size()));
        blocks_[socket_register_block][socket_interrupt_register] |= 0x04U;
    }

    [[nodiscard]] std::vector<std::uint8_t> transmitted(
        const std::uint16_t pointer, const std::size_t size) const {
        std::vector<std::uint8_t> result(size);
        for (std::size_t index = 0U; index < size; ++index) {
            const std::size_t offset =
                (static_cast<std::size_t>(pointer) + index) & (calc::network::w5500::socket_buffer_bytes-1U);
            result[index] = blocks_[socket_tx_block][offset];
        }
        return result;
    }

    [[nodiscard]] const std::vector<std::uint8_t>& block(
        const std::uint8_t value) const {
        return blocks_[value];
    }

    void set_tx_pointer(const std::uint16_t pointer) {
        set_u16(socket_register_block, socket_tx_write_register, pointer);
    }

    void fail_next_transfer() { fail_next_transfer_ = true; }
    void supply_udp(std::span<const std::uint8_t> packet,std::uint16_t pointer=2044,
        std::array<std::uint8_t,4> from={192,168,50,9},std::uint16_t port=68){
        app_udp_rx_pointer_=pointer;set_u16(25,socket_rx_read_register,pointer);
        std::vector<std::uint8_t> bytes{from[0],from[1],from[2],from[3],static_cast<std::uint8_t>(port>>8),static_cast<std::uint8_t>(port),static_cast<std::uint8_t>(packet.size()>>8),static_cast<std::uint8_t>(packet.size())};
        bytes.insert(bytes.end(),packet.begin(),packet.end());
        for(std::size_t i=0;i<bytes.size();++i)blocks_[27][(pointer+i)&2047]=bytes[i];
        set_u16(25,socket_rx_size_register,static_cast<std::uint16_t>(bytes.size()));
    }
    void supply_dhcp(std::span<const std::uint8_t> packet,std::uint16_t pointer=2044){
        udp_rx_pointer_=pointer;set_u16(29,socket_rx_read_register,pointer);
        std::vector<std::uint8_t> bytes{192,168,2,1,0,67,static_cast<std::uint8_t>(packet.size()>>8),static_cast<std::uint8_t>(packet.size())};
        bytes.insert(bytes.end(),packet.begin(),packet.end());
        for(std::size_t i=0;i<bytes.size();++i)blocks_[31][(pointer+i)&2047]=bytes[i];
        set_u16(29,socket_rx_size_register,static_cast<std::uint16_t>(bytes.size()));
    }
    void fail_after_transfers(std::size_t count) { fail_at_transfer_=transfer_count_+count; }
    std::size_t transfer_count() const { return transfer_count_; }
    void delay_send_completion(const bool delay) { delay_send_completion_ = delay; }
    void complete_send() {
        blocks_[socket_register_block][socket_interrupt_register] |= 0x10U;
    }

    [[nodiscard]] std::size_t abort_count() const { return abort_count_; }
    [[nodiscard]] const std::array<std::uint8_t, 3U>& last_header() const {
        return last_header_;
    }

private:
    static CalcResult begin_callback(void* context) {
        return static_cast<FakeW5500*>(context)->begin();
    }

    static CalcResult transfer_callback(void* context, const std::uint8_t* transmit,
                                        std::uint8_t* receive,
                                        const std::size_t size) {
        return static_cast<FakeW5500*>(context)->transfer(transmit, receive, size);
    }

    static CalcResult end_callback(void* context) {
        return static_cast<FakeW5500*>(context)->end();
    }

    static void abort_callback(void* context) {
        static_cast<FakeW5500*>(context)->abort();
    }

    CalcResult begin() {
        if (selected_) return CALC_ERROR_INVALID_STATE;
        selected_ = true;
        have_header_ = false;
        return CALC_OK;
    }

    CalcResult transfer(const std::uint8_t* transmit, std::uint8_t* receive,
                        const std::size_t size) {
        if (!selected_ || size == 0U || (transmit == nullptr) == (receive == nullptr))
            return CALC_ERROR_INVALID_ARGUMENT;
        ++transfer_count_;
        if (fail_next_transfer_ || transfer_count_==fail_at_transfer_) {
            fail_next_transfer_ = false;
            return CALC_ERROR_IO;
        }
        if (!have_header_) {
            if (transmit == nullptr || size != last_header_.size())
                return CALC_ERROR_INVALID_ARGUMENT;
            std::copy_n(transmit, size, last_header_.begin());
            address_ = static_cast<std::uint16_t>(
                (static_cast<std::uint16_t>(transmit[0]) << 8U) | transmit[1]);
            block_ = static_cast<std::uint8_t>(transmit[2] >> 3U);
            writing_ = (transmit[2] & 0x04U) != 0U;
            have_header_ = true;
            return CALC_OK;
        }
        if (block_ >= blocks_.size() || size - 1U > 65'535U - address_ ||
            writing_ != (transmit != nullptr)) {
            return CALC_ERROR_INVALID_ARGUMENT;
        }
        if (writing_) write_data(transmit, size);
        else std::copy_n(blocks_[block_].data() + address_, size, receive);
        address_=static_cast<std::uint16_t>(address_+size);
        return CALC_OK;
    }

    CalcResult end() {
        if (!selected_ || !have_header_) return CALC_ERROR_INVALID_STATE;
        selected_ = false;
        have_header_ = false;
        return CALC_OK;
    }

    void abort() {
        selected_ = false;
        have_header_ = false;
        ++abort_count_;
    }

    void write_data(const std::uint8_t* bytes, const std::size_t size) {
        if(block_==0U && address_==phy_register && size==1U){
            phy_writes.push_back(bytes[0]);
            // Link/speed/duplex are read-only status, supplied by the test peer.
            // Control writes cannot clear carrier merely by writing bit0=0.
            blocks_[0U][phy_register]=static_cast<std::uint8_t>((bytes[0]&0xf8U)|(blocks_[0U][phy_register]&7U));
            return;
        }
        if (block_ == 0U && address_ == mode_register && size == 1U &&
            (bytes[0] & 0x80U) != 0U) {
            blocks_[0U][mode_register] = 0U;
            return;
        }
        if (block_%4U == 1U &&
            address_ == socket_interrupt_register && size == 1U) {
            blocks_[block_][address_] &= static_cast<std::uint8_t>(~bytes[0]);
            return;
        }
        std::copy_n(bytes, size, blocks_[block_].data() + address_);
        if(block_%4U==1U && address_==0x1fU && size==1U)
            set_u16(block_,socket_tx_free_register,static_cast<std::uint16_t>(bytes[0]*1024U));
        if (block_%4U == 1U &&
            address_ == socket_command_register && size == 1U) {
            run_command(bytes[0]);
            blocks_[block_][address_] = 0U;
        }
    }

    void run_command(const std::uint8_t command) {
        auto& registers = blocks_[block_];
        switch (command) {
            case 0x01U:
                registers[socket_status_register] = registers[0]==0x84U ? 0x42U : registers[0]==2U ? 0x22U : 0x13U;
                break;
            case 0x04U:
                registers[socket_status_register] = 0x15U;
                break;
            case 0x08U:
            case 0x10U:
                registers[socket_status_register] = 0x00U;
                break;
            case 0x20U:
            case 0x21U:
                if (!delay_send_completion_) registers[socket_interrupt_register] |= 0x10U;
                break;
            case 0x40U: {
                const std::uint16_t current = get_u16(block_,
                                                      socket_rx_read_register);
                const std::uint16_t consumed =
                    static_cast<std::uint16_t>(current - (block_==1?acknowledged_rx_pointer_:block_==25?app_udp_rx_pointer_:udp_rx_pointer_));
                const std::uint16_t available = get_u16(block_,
                                                        socket_rx_size_register);
                set_u16(block_, socket_rx_size_register,
                        consumed < available
                            ? static_cast<std::uint16_t>(available - consumed)
                            : 0U);
                if(block_==1)acknowledged_rx_pointer_ = current;
                else if(block_==25)app_udp_rx_pointer_=current;
                else udp_rx_pointer_=current;
                break;
            }
            default:
                break;
        }
    }

    [[nodiscard]] std::uint16_t get_u16(const std::uint8_t block,
                                        const std::uint16_t address) const {
        return static_cast<std::uint16_t>(
            (static_cast<std::uint16_t>(blocks_[block][address]) << 8U) |
            blocks_[block][static_cast<std::size_t>(address) + 1U]);
    }

    void set_u16(const std::uint8_t block, const std::uint16_t address,
                 const std::uint16_t value) {
        blocks_[block][address] = static_cast<std::uint8_t>(value >> 8U);
        blocks_[block][static_cast<std::size_t>(address) + 1U] =
            static_cast<std::uint8_t>(value);
    }

    std::array<std::vector<std::uint8_t>, 32U> blocks_{};
    std::uint16_t udp_rx_pointer_{};
    std::uint16_t app_udp_rx_pointer_{};
    bool selected_{};
    bool have_header_{};
    bool writing_{};
    bool fail_next_transfer_{};
    bool delay_send_completion_{};
    std::uint8_t block_{};
    std::uint16_t address_{};
    std::uint16_t acknowledged_rx_pointer_{};
    std::size_t abort_count_{};
    std::size_t transfer_count_{},fail_at_transfer_{};
    std::array<std::uint8_t, 3U> last_header_{};
};

} // namespace calc::test
