#pragma once
// Importer'ların ortak, KAMUYA AÇIK OLMAYAN yardımcıları (core/src içinde kalır).
#include <cctype>
#include <charconv>
#include <cmath>
#include <version>
#ifndef __cpp_lib_to_chars
#include <cerrno>
#include <clocale>
#include <cstdlib>
#ifdef __APPLE__
#include <xlocale.h>
#endif
#endif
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
#ifdef __cpp_lib_to_chars
    const char* end = tok.data() + tok.size();
    auto [ptr, ec] = std::from_chars(tok.data(), end, out);
    return ec == std::errc{} && ptr == end && std::isfinite(out);
#else
    // libc++ (Emscripten) ondalık from_chars'ı sunmuyor. strtod_l "C" locale ile çağrılır ki
    // ondalık ayırıcı her zaman nokta olsun. strtod'un fazladan kabul ettikleri (baştaki boşluk,
    // ikinci işaret, onaltılık) elenir: iki yol aynı girdileri kabul etmeli.
    if (isSpace(tok.front()) || tok.front() == '+' ||
        tok.find_first_of("xX") != std::string_view::npos) {
        return false;
    }
    static const locale_t cLocale = newlocale(LC_ALL_MASK, "C", locale_t{});
    const std::string text(tok);   // strtod sıfırla biten metin ister
    char* ptr = nullptr;
    errno = 0;
    out = strtod_l(text.c_str(), &ptr, cLocale);
    if (errno == ERANGE && out == 0.0) return false;   // from_chars da alttan taşmayı reddeder
    return ptr == text.c_str() + text.size() && std::isfinite(out);
#endif
}

} // namespace meshkit::io
