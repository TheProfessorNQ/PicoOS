#pragma once
#include "Wire.h"
#define HEX 16
#define BIN 2
struct Stream {
    template<class... T> void print(T...) {}
    template<class... T> void println(T...) {}
};
