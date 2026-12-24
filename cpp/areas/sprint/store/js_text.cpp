// Domain: sprint-human-gates
#include "js_text.hpp"

namespace actio::sprint {
std::u16string jsText(std::string_view wtf8) {
    std::u16string result;
    result.reserve(wtf8.size());
    for (std::size_t i = 0; i < wtf8.size();) {
        const auto lead = static_cast<unsigned char>(wtf8[i]);
        const std::size_t size = lead < 0x80 ? 1 : lead < 0xe0 ? 2 : lead < 0xf0 ? 3 : 4;
        char32_t point = size == 1 ? lead : lead & (0xff >> (size + 1));
        for (std::size_t k = 1; k < size && i + k < wtf8.size(); ++k)
            point = (point << 6) | (static_cast<unsigned char>(wtf8[i + k]) & 0x3f);
        i += size;
        if (point >= 0x10000) {
            result += static_cast<char16_t>(0xd800 + ((point - 0x10000) >> 10));
            result += static_cast<char16_t>(0xdc00 + ((point - 0x10000) & 0x3ff));
        } else {
            result += static_cast<char16_t>(point);
        }
    }
    return result;
}

std::string storedText(std::u16string_view text) {
    std::string result;
    result.reserve(text.size() * 3);
    const auto tail = [&](char32_t bits) { result += static_cast<char>(0x80 | (bits & 0x3f)); };
    for (std::size_t i = 0; i < text.size(); ++i) {
        char32_t point = text[i];
        if (point >= 0xd800 && point < 0xdc00 && i + 1 < text.size() && text[i + 1] >= 0xdc00 && text[i + 1] < 0xe000)
            point = 0x10000 + ((point - 0xd800) << 10) + (text[++i] - 0xdc00);
        if (point < 0x80) {
            result += static_cast<char>(point);
        } else if (point < 0x800) {
            result += static_cast<char>(0xc0 | (point >> 6));
            tail(point);
        } else if (point < 0x10000) {
            result += static_cast<char>(0xe0 | (point >> 12));
            tail(point >> 6);
            tail(point);
        } else {
            result += static_cast<char>(0xf0 | (point >> 18));
            tail(point >> 12);
            tail(point >> 6);
            tail(point);
        }
    }
    return result;
}
}
