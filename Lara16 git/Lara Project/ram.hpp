#pragma once
#include "libs.hpp"

static constexpr size_t MEMSIZE = 16777216;

class RAM {
private:
    U8* memory = nullptr;
    bool DEBUG = false;
public:
    U32 size = 0;
    void* iochip = nullptr;
    void* machine = nullptr;
    RAM(U32 size, bool debug, bool sound_enabled);

    // 8 bit
    U8 read8(uint32_t addr);
    void    write8(uint32_t addr, uint16_t value);

    // 16 bit
    U16 read16(uint32_t addr);
    void write16(uint32_t addr, uint16_t value);
};