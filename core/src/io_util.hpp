#pragma once
// Importer'ların ortak, KAMUYA AÇIK OLMAYAN yardımcıları (core/src içinde kalır).
#include <cctype>
#include <charconv>
#include <cmath>
#include <filesystem>
#include <string>
#include <string_view>
#include <system_error>

#include "meshkit/report/result.hpp"

namespace meshkit::io {

// Dosyanın bütün baytlarını okur. Yok, dosya değil ya da okunamıyorsa hata döner.
Result<std::string> readFileBytes(const std::filesystem::path& path);

inline bool isSpace(char c) { return std::isspace(static_cast<unsigned char>(c)) != 0; }

// UTF-8 BOM'unu (EF BB BF) atar.
inline std::string_view stripBom(std::string_view s) {
    if (s.size() >= 3 && static_cast<unsigned char>(s[0]) == 0xEF &&
        static_cast<unsigned char>(s[1]) == 0xBB && static_cast<unsigned char>(s[2]) == 0xBF) {
        s.remove_prefix(3);
    }
    return s;
}

// Sonlu bir double okur ("+1.5" dahil). Token'ın TAMAMI sayı olmalı.
inline bool parseDouble(std::string_view tok, double& out) {
    if (!tok.empty() && tok.front() == '+') tok.remove_prefix(1);   // from_chars '+' kabul etmez
    if (tok.empty()) return false;
    const char* end = tok.data() + tok.size();
    auto [ptr, ec] = std::from_chars(tok.data(), end, out);
    return ec == std::errc{} && ptr == end && std::isfinite(out);
}

} // namespace meshkit::io
