#pragma once
#include <cstddef>

namespace ImageHeader {

enum class Format { Unknown, Png, Jpeg };

struct Info {
    Format format = Format::Unknown;
    int width = 0;
    int height = 0;
};

bool Read(const unsigned char* data, size_t size, Info& out);

}
