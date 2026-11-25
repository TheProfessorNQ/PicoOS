#include <Arduino.h>
#include <cstdlib>
#include <iostream>
#include "stm32_wire_hal_extract.hpp"
extern "C" void __wrap_HAL_I2C_EV_IRQHandler(I2C_HandleTypeDef*);
namespace {
unsigned received{}, transmitted{}, listened{};
bool buffered=true, rearm=false, stopping=false;
void require(bool value, const char* text) { if (!value) { std::cerr<<text<<'\n'; std::exit(1); } }
}
void HAL_I2C_SlaveRxCpltCallback(I2C_HandleTypeDef* h) {
    ++received;
    if (rearm) { h->XferCount=1; h->State=HAL_I2C_STATE_BUSY_RX_LISTEN; h->Instance->CR2|=I2C_IT_BUF|I2C_IT_EVT|I2C_IT_ERR; }
}
void HAL_I2C_ListenCpltCallback(I2C_HandleTypeDef* h) {
    ++listened; h->State=HAL_I2C_STATE_LISTEN; h->Instance->CR1|=I2C_CR1_ACK;
    h->Instance->CR2|=I2C_IT_EVT|I2C_IT_ERR;
}
void I2C_ITError(I2C_HandleTypeDef*) { require(false,"unexpected HAL error path in STOP regression"); }
void HAL_I2C_SlaveTxCpltCallback(I2C_HandleTypeDef*) { ++transmitted; }
extern "C" void __real_HAL_I2C_EV_IRQHandler(I2C_HandleTypeDef* h) {
    if (stopping) { I2C_Slave_STOPF(h); return; }
    if (h->State == HAL_I2C_STATE_BUSY_RX_LISTEN) {
        if (buffered) I2C_SlaveReceive_BTF(h); else I2C_SlaveReceive_RXNE(h);
    } else if (h->State == HAL_I2C_STATE_BUSY_TX_LISTEN) {
        if (buffered) I2C_SlaveTransmit_BTF(h); else I2C_SlaveTransmit_TXE(h);
    }
}
int main() {
    WireRegisters regs; std::uint8_t bytes[40]{};
    I2C_HandleTypeDef h{&regs,bytes,1,HAL_I2C_STATE_BUSY_RX_LISTEN};
    regs.DR=0x50;
    __real_HAL_I2C_EV_IRQHandler(&h);
    require(h.XferCount==0 && received==0 && h.State==HAL_I2C_STATE_BUSY_RX_LISTEN,
        "upstream BTF regression no longer matches pinned source; review adapter");
    h={&regs,bytes,1,HAL_I2C_STATE_BUSY_RX_LISTEN}; rearm=true;
    for (unsigned n=0;n<32;++n) { regs.DR=n; __wrap_HAL_I2C_EV_IRQHandler(&h); }
    require(received==32 && h.XferCount==1 && h.State==HAL_I2C_STATE_BUSY_RX_LISTEN,
        "buffered one-byte receive did not rearm");
    for (unsigned n=0;n<32;++n) require(bytes[n]==n,"buffered receive order changed");
    rearm=false; buffered=false; received=0;
    h={&regs,bytes,1,HAL_I2C_STATE_BUSY_RX_LISTEN};
    __wrap_HAL_I2C_EV_IRQHandler(&h);
    require(received==1 && h.State==HAL_I2C_STATE_LISTEN,"RXNE callback duplicated");
    for (bool b : {false,true}) {
        buffered=b; transmitted=0; h={&regs,bytes,2,HAL_I2C_STATE_BUSY_TX_LISTEN};
        __wrap_HAL_I2C_EV_IRQHandler(&h); require(transmitted==0,"premature transmit completion");
        __wrap_HAL_I2C_EV_IRQHandler(&h);
        require(transmitted==1 && h.State==HAL_I2C_STATE_LISTEN && h.PreviousState==I2C_STATE_SLAVE_BUSY_TX,
            "TXE/BTF completion missing or duplicated");
    }
    // Last receive byte and STOP co-pending: actual HAL STOP callback must
    // account for the byte once, then close/re-enable listening even though
    // Arduino Wire rearms one-byte reception from its RX completion callback.
    regs={}; regs.DR=0x5a; regs.SR1=I2C_FLAG_RXNE|0x10;
    h={&regs,bytes,1,HAL_I2C_STATE_BUSY_RX_LISTEN};
    rearm=true; stopping=true; received=listened=0;
    __wrap_HAL_I2C_EV_IRQHandler(&h);
    require(received==1 && bytes[0]==0x5a,"STOP last byte missing or duplicated");
    require(listened==1 && h.State==HAL_I2C_STATE_LISTEN && (regs.CR1&I2C_CR1_ACK),
        "STOP/RXNE callback rearmed receive with ACK off and skipped listen completion");
    std::cout<<"Pinned HAL BTF and STOP/RXNE completion checks passed\n";
}
