#include "aligned_w5500_test_wire.hpp"
using calc::test::Wire;
using calc::test::require;
int main() {
    using namespace calc;
    Wire wire; Wire::instance=&wire;
    expansion_stub::gpio_written=Wire::select;
    expansion_stub::spi_byte=Wire::byte;
    expansion_stub::allow_pio=true;expansion_stub::complete_burst=true;expansion_stub::stream_loopback=true;
    auto& bus=hal::expansion_bus();
    require(bus.configure(expansion::Profile::aligned_memory_w5500)==CALC_OK &&
        bus.acquire(expansion::Client::memory,wire.memory)==CALC_OK,"memory retains logical lease");
    hal::AlignedW5500Spi spi;
    require(spi.initialize()==CALC_OK,"private aligned transport initialized");
    network::w5500::Device device(spi.interface());
    network::w5500::TcpStream stream(device,{nullptr,[](void*)->std::uint64_t{return 0;}});
    const auto operation=[&](auto action) {
        const auto admitted=spi.begin_operation();
        if(admitted!=CALC_OK) return admitted;
        wire.check_operation=true;
        const auto result=action();
        const auto finished=spi.end_operation();
        wire.check_operation=false;
        return finished!=CALC_OK ? finished : result;
    };
    const network::w5500::NetworkConfiguration config{{2,0x50,0xc2,0,0,1},
        {192,168,50,2},{255,255,255,0},{192,168,50,1}};
    require(operation([&]{return stream.initialize(config);})==CALC_OK && stream.available(),
        "actual register driver initializes through actual HAL byte path");
    CalcTcpStreamOpenRequest request{};request.struct_size=sizeof(request);
    request.ipv4_address[0]=192;request.ipv4_address[1]=168;request.ipv4_address[2]=50;request.ipv4_address[3]=1;
    request.port=22;request.timeout_milliseconds=1000;
    CalcTcpStreamHandle handle{};
    require(operation([&]{return stream.open(request,handle);})==CALC_OK && handle!=0,"TCP open through aligned HAL");
    wire.chip.establish();
    CalcTcpStreamStatus status{};status.struct_size=sizeof(status);
    require(operation([&]{return stream.status(handle,status);})==CALC_OK &&
        status.state==CALC_TCP_STREAM_CONNECTED,"TCP connected status");
    std::array<std::uint8_t,4096> tx{},rx{};
    for(unsigned i=0;i<tx.size();++i) tx[i]=static_cast<std::uint8_t>((i*37U)^0x5aU);
    wire.chip.set_tx_pointer(16380);
    std::size_t sent{},received{};
    for(unsigned offset=0;offset<tx.size();offset+=CALC_TCP_STREAM_MAXIMUM_IO_BYTES)
        require(operation([&]{return stream.write(handle,tx.data()+offset,CALC_TCP_STREAM_MAXIMUM_IO_BYTES,sent);})==CALC_OK &&
            sent==CALC_TCP_STREAM_MAXIMUM_IO_BYTES,"TCP writes honor public 1 KiB call bound");
    require(wire.chip.transmitted(16380,tx.size())==std::vector<std::uint8_t>(tx.begin(),tx.end()),
        "4 KiB TCP write wraps chip ring with exact bytes");
    wire.chip.supply_rx(tx,16380);
    for(unsigned offset=0;offset<rx.size();offset+=CALC_TCP_STREAM_MAXIMUM_IO_BYTES)
        require(operation([&]{return stream.read(handle,rx.data()+offset,CALC_TCP_STREAM_MAXIMUM_IO_BYTES,received);})==CALC_OK &&
            received==CALC_TCP_STREAM_MAXIMUM_IO_BYTES,"TCP reads honor public 1 KiB call bound");
    require(rx==tx,
        "4 KiB TCP read wraps chip ring and acknowledges exact bytes");
    expansion::Ticket memory_turn{};
    require(bus.begin(wire.memory,memory_turn)==CALC_OK,"memory takes between-operation turn");
    const auto frames=wire.frames;
    bool invoked{};
    require(operation([&]()->CalcResult{invoked=true;return stream.status(handle,status);})==CALC_ERROR_RESOURCE_BUSY &&
        !invoked && wire.frames==frames,"contention rejected before invoking or mutating socket operation");
    hal::SerialPsram ram(hal::SerialPsram::Mode::shared_candidate);
    std::array<std::uint32_t,3> words{};
    require(ram.open()==CALC_OK,"memory opens while TCP remains logically connected");
    auto memory_transport=ram.transport();
    require(memory_transport.exchange(memory_transport.context,memory::serial::identity_frame(),words)==CALC_OK &&
        ram.close()==CALC_OK && bus.end(memory_turn)==CALC_OK,"memory uses bus between network operations");
    require(operation([&]{return stream.status(handle,status);})==CALC_OK && status.state==CALC_TCP_STREAM_CONNECTED &&
        status.bytes_sent==tx.size() && status.bytes_received==rx.size(),"network survives memory pin handoff with counts intact");
    require(operation([&]{return stream.close(handle);})==CALC_OK && spi.close()==CALC_OK &&
        bus.release(wire.memory)==CALC_OK && expansion_stub::allocated_sms==0U && !expansion_stub::overlapping_sms,
        "network and memory clean up all private resources");
    std::cout<<"W5500 Device/TcpStream over actual aligned HAL byte transport passed; emulated chip only\n";
}
