// Interpretacao pura das leituras de identificacao dos radios no POST (sem Arduino).
#pragma once
#include <stdint.h>

// CC1101: registrador de status VERSION (0x31) lido com bits de leitura+rajada (0xC0).
constexpr uint8_t CC1101_READ_VERSION = 0xF1;
// NRF24L01: comando R_REGISTER (0x00 | reg) para SETUP_AW (0x03); reset = 0x03.
constexpr uint8_t NRF24_READ_SETUP_AW = 0x03;

// Ok = chip conhecido; Absent = barramento parado em 0x00/0xFF (nada respondendo);
// Unexpected = respondeu algo diferente (fiacao/CS trocado ou outro chip).
enum class ChipCheck { Ok, Absent, Unexpected };

inline ChipCheck cc1101_check(uint8_t version) {
    if (version == 0x00 || version == 0xFF) return ChipCheck::Absent;
    if (version == 0x14 || version == 0x04 || version == 0x07 || version == 0x17) return ChipCheck::Ok;
    return ChipCheck::Unexpected;
}

inline ChipCheck nrf24_check(uint8_t setupAw) {
    if (setupAw == 0x00 || setupAw == 0xFF) return ChipCheck::Absent;
    if (setupAw >= 1 && setupAw <= 3) return ChipCheck::Ok;
    return ChipCheck::Unexpected;
}
