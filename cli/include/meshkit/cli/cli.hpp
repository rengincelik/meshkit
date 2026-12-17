#pragma once
// meshcheck komut satırı: argüman ayrıştırma ve çalıştırma. main.cpp'den ayrıldı ki testler
// gerçek bir süreç başlatmadan çıkış kodunu ve çıktıyı doğrulayabilsin.
#include <cstddef>
#include <iosfwd>
#include <optional>
#include <string>
#include <vector>

#include "meshkit/report/result.hpp"

namespace meshkit::cli {

struct Options {
    std::string inputPath;
    std::optional<std::string> jsonPath;   // "-" = stdout
    std::size_t maxIssues = 100;           // sorun türü başına; ValidationOptions::maxIssuesPerCode
    bool help = false;
    bool version = false;
};

// args: program adı HARİÇ argümanlar. --help/--version görülürse diğer eksikler (girdi dosyası
// gibi) hata sayılmaz. Hatalarda ErrorCode::InvalidArgument döner.
Result<Options> parseArgs(const std::vector<std::string>& args);

// Çıkış kodları:
//   0  bütün analizler Passed (Info sorunlar durumu etkilemez)
//   1  mesh'te sorun bulundu: en az bir analiz Warnings ya da Failed
//   2  araç hatası: argüman hatası, dosya okunamadı/bozuk, JSON yazılamadı
int run(const std::vector<std::string>& args, std::ostream& out, std::ostream& err);

// --help çıktısı.
std::string usage();

} // namespace meshkit::cli
