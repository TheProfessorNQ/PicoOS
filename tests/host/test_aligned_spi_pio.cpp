#include <array>
#include <cstdint>
#include <cstdlib>
#include <deque>
#include <fstream>
#include <iostream>
#include <regex>
#include <string>
#include <vector>

namespace {
void require(bool value,const char* message) {
    if(!value) { std::cerr<<message<<'\n'; std::exit(1); }
}
struct Instruction { bool output{}; unsigned side{},cycles{}; };
std::vector<Instruction> load() {
    std::ifstream source(SPI_PIO_SOURCE);
    require(source.good(),"real SPI PIO source readable");
    std::vector<Instruction> result;
    std::string line;
    bool version{},sideset{};
    const std::regex syntax(R"(^\s*(out|in) pins, 1 side ([01]) \[([0-9]+)\]\s*$)");
    while(std::getline(source,line)) {
        line=line.substr(0,line.find(';'));
        const auto first=line.find_first_not_of(" \t\r");
        if(first==std::string::npos) continue;
        line=line.substr(first,line.find_last_not_of(" \t\r")-first+1U);
        if(line==".pio_version 0") { version=true; continue; }
        if(line==".side_set 1") { sideset=true; continue; }
        if(line==".program picoos_accessory_spi") continue;
        std::smatch match;
        require(std::regex_match(line,match,syntax),"PIO source changed; review interpreter");
        result.push_back({match[1]=="out",static_cast<unsigned>(std::stoul(match[2])),
            1U+static_cast<unsigned>(std::stoul(match[3]))});
    }
    require(version && sideset && result.size()==2U && result[0].output && !result[1].output,
        "mode-0 output/input wrap contract");
    return result;
}
// Interpret source instructions with the HAL's 8-bit MSB-first shifts and
// separate four-word FIFOs. CPU pauses exercise starvation and backpressure;
// this is digital behavior only, not a GPIO propagation/timing measurement.
void exercise(const std::vector<Instruction>& code,unsigned bytes,unsigned pause_period) {
    std::vector<std::uint8_t> tx(bytes),rx;
    for(unsigned i=0;i<bytes;++i) tx[i]=static_cast<std::uint8_t>((i*73U)^0xa5U);
    std::deque<std::uint32_t> tx_fifo,rx_fifo;
    std::vector<unsigned> wire;
    unsigned pc{},clock{},mosi{},shifted{8},sampled{},sent{},cycles{},last_rise{},rises{};
    unsigned tx_stalls{},rx_stalls{};
    std::uint32_t osr{},isr{};
    bool pending_push{};
    const unsigned limit=bytes*500U+1000U;
    for(unsigned step=0;step<limit;++step) {
        const bool cpu= pause_period==0U || step%pause_period<3U;
        // Deliberately let the producer run ahead of the paused receiver.
        // The real HAL services both, but preemption may leave either FIFO full.
        if(sent<bytes && tx_fifo.size()<4U)
            tx_fifo.push_back(static_cast<std::uint32_t>(tx[sent++])<<24U);
        if(cpu) {
            if(!rx_fifo.empty()) {
                rx.push_back(static_cast<std::uint8_t>(rx_fifo.front())); rx_fifo.pop_front();
            }
        }
        const auto op=code[pc];
        clock=op.side; // side-set takes effect even when the instruction stalls
        if(op.output) {
            require(clock==0U,"TX starvation must park clock low");
            if(shifted==8U) {
                if(tx_fifo.empty()) {
                    ++tx_stalls; ++cycles;
                    if(rx.size()==bytes) break;
                    continue;
                }
                osr=tx_fifo.front();tx_fifo.pop_front();shifted=0;
            }
            mosi=osr>>31U; osr<<=1U; ++shifted;
            wire.push_back(mosi);
        } else {
            require(clock==1U,"SPI samples on high half");
            if(!pending_push) {
                if(rises!=0U) require(cycles-last_rise>=4U,"no truncated clock period");
                last_rise=cycles;++rises;
                // Return a different stream so output and input ordering are
                // checked independently instead of merely comparing loopback.
                const auto bit_index=rises-1U;
                const auto byte=static_cast<std::uint8_t>(0x3cU^(bit_index/8U)*19U);
                isr=(isr<<1U)|((byte>>(7U-bit_index%8U))&1U);
                if(++sampled==8U) pending_push=true;
            }
            if(pending_push) {
                if(rx_fifo.size()==4U) {++rx_stalls;++cycles;continue;}
                rx_fifo.push_back(isr);isr=0;sampled=0;pending_push=false;
            }
        }
        cycles+=op.cycles;pc=(pc+1U)%static_cast<unsigned>(code.size());
    }
    require(rx.size()==bytes && wire.size()==bytes*8U && rises==bytes*8U && clock==0U,
        "exact byte count and final low-clock starvation");
    for(unsigned bit=0;bit<wire.size();++bit)
        require(wire[bit]==((tx[bit/8U]>>(7U-bit%8U))&1U),"full-word writes produce exact MSB-first wire bytes");
    for(unsigned i=0;i<bytes;++i)
        require(rx[i]==static_cast<std::uint8_t>(0x3cU^i*19U),"autopush yields low eight bits in order");
    require(tx_stalls>0U,"final TX starvation exercised");
    if(pause_period!=0U && bytes>16U) require(rx_stalls>0U,"CPU pause exercises RX backpressure");
}
}
int main() {
    const auto code=load();
    require(code[0].cycles==2U && code[1].cycles==2U,"divider arithmetic assumes four cycles per bit");
    for(const unsigned bytes:{1U,3U,17U,4096U}) {
        exercise(code,bytes,0);
        exercise(code,bytes,211);
    }
    std::cout<<"SPI source-level FIFO/bit ordering/starvation model passed; no electrical timing claim\n";
}
