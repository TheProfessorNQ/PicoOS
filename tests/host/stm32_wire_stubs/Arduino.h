#pragma once
#include <cstdint>
using HAL_I2C_StateTypeDef = std::uint32_t;
constexpr std::uint32_t HAL_I2C_STATE_READY=0x20, HAL_I2C_STATE_BUSY_TX=0x21,
    HAL_I2C_STATE_BUSY_RX=0x22, HAL_I2C_STATE_LISTEN=0x28,
    HAL_I2C_STATE_BUSY_TX_LISTEN=0x29, HAL_I2C_STATE_BUSY_RX_LISTEN=0x2A,
    HAL_I2C_MODE_SLAVE=0x20, HAL_I2C_MODE_MASTER=0x10, HAL_I2C_ERROR_NONE=0,
    I2C_IT_BUF=0x400, I2C_IT_EVT=0x200, I2C_IT_ERR=0x100,
    I2C_CR2_DMAEN=0x800, I2C_CR1_ACK=0x400, I2C_NO_OPTION_FRAME=0xFFFF0000U,
    I2C_FLAG_BTF=4, I2C_FLAG_RXNE=0x40, SET=1, HAL_I2C_ERROR_AF=4,
    I2C_STATE_NONE=0, HAL_DMA_STATE_READY=0, HAL_OK=0;
constexpr std::uint32_t I2C_STATE_MSK=(HAL_I2C_STATE_BUSY_TX|HAL_I2C_STATE_BUSY_RX)&~HAL_I2C_STATE_READY;
constexpr std::uint32_t I2C_STATE_SLAVE_BUSY_RX=(HAL_I2C_STATE_BUSY_RX&I2C_STATE_MSK)|HAL_I2C_MODE_SLAVE;
constexpr std::uint32_t I2C_STATE_SLAVE_BUSY_TX=(HAL_I2C_STATE_BUSY_TX&I2C_STATE_MSK)|HAL_I2C_MODE_SLAVE;
#define USE_HAL_I2C_REGISTER_CALLBACKS 0
struct WireRegisters { std::uint32_t DR{}, CR2{I2C_IT_BUF|I2C_IT_EVT|I2C_IT_ERR}, CR1{1|I2C_CR1_ACK}, SR1{}; };
struct DMA_HandleTypeDef { void (*XferAbortCallback)(DMA_HandleTypeDef*){}; };
struct I2C_HandleTypeDef {
    WireRegisters* Instance{};
    std::uint8_t* pBuffPtr{};
    std::uint16_t XferCount{};
    std::uint32_t State{}, PreviousState{}, Mode{HAL_I2C_MODE_SLAVE}, ErrorCode{};
    std::uint32_t XferOptions{};
    DMA_HandleTypeDef *hdmarx{}, *hdmatx{};
};
#define CLEAR_BIT(reg,bits) ((reg) &= ~(bits))
#define __HAL_I2C_CLEAR_STOPFLAG(h) ((h)->Instance->SR1 &= ~0x10U)
#define __HAL_I2C_GET_FLAG(h,bits) (((h)->Instance->SR1 & (bits)) ? SET : 0)
#define I2C_GET_DMA_REMAIN_DATA(h) 0
inline int HAL_DMA_GetState(DMA_HandleTypeDef*) { return HAL_DMA_STATE_READY; }
inline int HAL_DMA_Abort_IT(DMA_HandleTypeDef*) { return HAL_OK; }
inline void I2C_DMAAbort(DMA_HandleTypeDef*) {}
void I2C_ITError(I2C_HandleTypeDef*);
constexpr std::uint32_t HAL_I2C_MODE_NONE=0;
#define __HAL_I2C_DISABLE_IT(h,bits) ((h)->Instance->CR2 &= ~(bits))
void HAL_I2C_SlaveRxCpltCallback(I2C_HandleTypeDef*);
void HAL_I2C_SlaveTxCpltCallback(I2C_HandleTypeDef*);
void HAL_I2C_ListenCpltCallback(I2C_HandleTypeDef*);
