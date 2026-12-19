#include "ram.hpp"
#include "cpu.hpp"
#include "ports.hpp"

using namespace std;

RAM::RAM(U32 size, bool debug, bool sound_enabled) {
    this->size = size & 0xFFFFFF;
    memory = new U8[this->size];
    DEBUG = debug;
}

// 8 bit
U8 RAM::read8(uint32_t addr) { 
    if (addr >= PORTBASE)
        return ((IOCHIP*)iochip)->read8((addr & 0xFFFFFF) - PORTBASE);
    else if (!(addr < size)) {
        ((CPU*)machine)->Interrupt(0xFF);
        return (U8)0;
    }

    return memory[(addr & 0xFFFFFF)];
}
void RAM::write8(uint32_t addr, uint16_t value) { 
    if (addr >= PORTBASE){
        ((IOCHIP*)iochip)->write8((addr & 0xFFFFFF) - PORTBASE, value);
        return;
    }
    else if (!(addr < size)){
        ((CPU*)machine)->Interrupt(0xFF);
        return;
    }

    memory[(addr & 0xFFFFFF)] = uint8_t(value);
}

// 16 bit
U16 RAM::read16(uint32_t addr) {
    if (addr >= PORTBASE)
        return ((IOCHIP*)iochip)->read16((addr & 0xFFFFFF) - PORTBASE);
    else if (!(addr < size)) {
        ((CPU*)machine)->Interrupt(0xFF);
        return (U16)0;
    }

    uint32_t a = addr & 0xFFFFFF;
    return (U16(memory[a]) << 8) | U16(memory[a + 1]);
}
void RAM::write16(uint32_t addr, uint16_t value) {
    if (addr >= PORTBASE)
    {
        ((IOCHIP*)iochip)->write16((addr & 0xFFFFFF) - PORTBASE, value);
        return;
    }
    else if (!(addr < size)) {
        ((CPU*)machine)->Interrupt(0xFF);
        return;
    }

    memory[(addr & 0xFFFFFF)] = uint8_t(value >> 8); memory[(addr & 0xFFFFFF) + 1] = uint8_t(value);
}

