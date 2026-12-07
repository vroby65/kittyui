#include "kittyui/kitty.hpp"

#include <algorithm>

namespace kittyui {
namespace {

std::string base64(std::string_view input) {
    constexpr char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string result;
    result.reserve((input.size() + 2) / 3 * 4);
    for (std::size_t i = 0; i < input.size(); i += 3) {
        const auto a = static_cast<unsigned char>(input[i]);
        const unsigned b = i + 1 < input.size() ? static_cast<unsigned char>(input[i + 1]) : 0;
        const unsigned c = i + 2 < input.size() ? static_cast<unsigned char>(input[i + 2]) : 0;
        result += alphabet[a >> 2];
        result += alphabet[((a & 3) << 4) | (b >> 4)];
        result += i + 1 < input.size() ? alphabet[((b & 15) << 2) | (c >> 6)] : '=';
        result += i + 2 < input.size() ? alphabet[c & 63] : '=';
    }
    return result;
}

}

std::vector<std::string> kittyPackets(std::string_view png, std::uint32_t id, int columns, int rows) {
    constexpr std::size_t chunk = 3072;
    std::vector<std::string> packets;
    for (std::size_t offset = 0; offset < png.size(); offset += chunk) {
        std::string packet = "\x1b_G";
        if (offset == 0) {
            packet += "a=T,f=100,t=d,i=" + std::to_string(id) + ",p=1,q=2,c=" +
                      std::to_string(columns) + ",r=" + std::to_string(rows) + ",C=1,";
        }
        packet += png.size() - offset > chunk ? "m=1;" : "m=0;";
        packet += base64(png.substr(offset, chunk));
        packet += "\x1b\\";
        packets.push_back(std::move(packet));
    }
    return packets;
}

std::string kittyDelete(std::uint32_t id) {
    return "\x1b_Ga=d,d=I,i=" + std::to_string(id) + ",q=2\x1b\\";
}

std::string kittyQuery(std::uint32_t id) {
    return "\x1b_Gi=" + std::to_string(id) + ",s=1,v=1,a=q,t=d,f=24;AAAA\x1b\\\x1b[c";
}

}
