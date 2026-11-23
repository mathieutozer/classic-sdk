#pragma once
#include <stddef.h>
#include <stdint.h>
// Streaming CRC32, with a 64-byte table and no allocation. Compatible with zlib.
class LinkCRC32 {
public:
    void update(const void* bytes,size_t count) {
        static const uint32_t table[]={0x00000000,0x1db71064,0x3b6e20c8,0x26d930ac,0x76dc4190,0x6b6b51f4,0x4db26158,0x5005713c,
            0xedb88320,0xf00f9344,0xd6d6a3e8,0xcb61b38c,0x9b64c2b0,0x86d3d2d4,0xa00ae278,0xbdbdf21c};
        const auto* data=static_cast<const uint8_t*>(bytes);
        while(count--){mValue^=*data++;mValue=(mValue>>4)^table[mValue&15];mValue=(mValue>>4)^table[mValue&15];}
    }
    uint32_t value() const { return mValue^0xffffffffu; }
private:
    uint32_t mValue=0xffffffffu;
};
