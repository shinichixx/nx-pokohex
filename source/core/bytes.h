// PoKoHeX - Pokopia save editor for Nintendo Switch homebrew
// Port of PokoHex (https://github.com/berichan/PokoHex), GPLv3.
#pragma once
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <string>

namespace poko {

// Thrown for user-facing problems (bad input, unsupported save). Message is shown in the UI.
struct SaveError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

inline uint16_t rd16(const uint8_t* p) { return (uint16_t)(p[0] | (p[1] << 8)); }
inline int16_t rd16s(const uint8_t* p) { return (int16_t)rd16(p); }
inline uint32_t rd32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
inline uint64_t rd64(const uint8_t* p) { return (uint64_t)rd32(p) | ((uint64_t)rd32(p + 4) << 32); }
inline void wr16(uint8_t* p, uint16_t v) {
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}
inline void wr32(uint8_t* p, uint32_t v) {
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

}  // namespace poko
