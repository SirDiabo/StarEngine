#include "ImageHeader.h"

namespace {

unsigned int ReadBigEndian32(const unsigned char* p) {
    return ((unsigned int)p[0] << 24) | ((unsigned int)p[1] << 16) | ((unsigned int)p[2] << 8) | (unsigned int)p[3];
}

unsigned int ReadBigEndian16(const unsigned char* p) {
    return ((unsigned int)p[0] << 8) | (unsigned int)p[1];
}

bool ReadPng(const unsigned char* data, size_t size, ImageHeader::Info& out) {
    static const unsigned char signature[8] = { 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A };
    if (size < 24) return false;
    for (int i = 0; i < 8; i++) {
        if (data[i] != signature[i]) return false;
    }
    if (ReadBigEndian32(data + 8) != 13) return false;
    if (data[12] != 'I' || data[13] != 'H' || data[14] != 'D' || data[15] != 'R') return false;
    const unsigned int width = ReadBigEndian32(data + 16);
    const unsigned int height = ReadBigEndian32(data + 20);
    if (width == 0 || height == 0 || width > 0x7FFFFFFF || height > 0x7FFFFFFF) return false;
    out.format = ImageHeader::Format::Png;
    out.width = (int)width;
    out.height = (int)height;
    return true;
}

bool IsStartOfFrame(unsigned char marker) {
    return marker >= 0xC0 && marker <= 0xCF && marker != 0xC4 && marker != 0xC8 && marker != 0xCC;
}

bool ReadJpeg(const unsigned char* data, size_t size, ImageHeader::Info& out) {
    if (size < 4 || data[0] != 0xFF || data[1] != 0xD8) return false;
    size_t pos = 2;
    while (pos + 4 <= size) {
        if (data[pos] != 0xFF) return false;
        while (pos < size && data[pos] == 0xFF) pos++;
        if (pos >= size) return false;
        const unsigned char marker = data[pos++];
        if (marker == 0x01 || (marker >= 0xD0 && marker <= 0xD8)) continue;
        if (marker == 0xD9 || marker == 0xDA) return false;
        if (pos + 2 > size) return false;
        const unsigned int length = ReadBigEndian16(data + pos);
        if (length < 2) return false;
        if (IsStartOfFrame(marker)) {
            if (length < 8 || pos + 7 > size) return false;
            const unsigned int height = ReadBigEndian16(data + pos + 3);
            const unsigned int width = ReadBigEndian16(data + pos + 5);
            if (width == 0 || height == 0) return false;
            out.format = ImageHeader::Format::Jpeg;
            out.width = (int)width;
            out.height = (int)height;
            return true;
        }
        pos += length;
    }
    return false;
}

}

bool ImageHeader::Read(const unsigned char* data, size_t size, Info& out) {
    out = Info();
    if (!data || size == 0) return false;
    if (ReadPng(data, size, out)) return true;
    out = Info();
    if (ReadJpeg(data, size, out)) return true;
    out = Info();
    return false;
}
