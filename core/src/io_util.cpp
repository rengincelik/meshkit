#include "io_util.hpp"

#include <fstream>

namespace meshkit::io {

Result<std::string> readFileBytes(const std::filesystem::path& path) {
    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) {
        return fail(ErrorCode::FileNotFound, "File not found: " + path.string());
    }
    if (!std::filesystem::is_regular_file(path, ec)) {
        return fail(ErrorCode::FileReadFailed, "Not a regular file: " + path.string());
    }

    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) return fail(ErrorCode::FileReadFailed, "Cannot open file: " + path.string());

    const std::streamsize size = file.tellg();
    if (size < 0) return fail(ErrorCode::FileReadFailed, "Cannot determine file size: " + path.string());
    file.seekg(0, std::ios::beg);

    std::string bytes(static_cast<std::size_t>(size), '\0');
    if (size > 0 && !file.read(bytes.data(), size)) {
        return fail(ErrorCode::FileReadFailed, "Read error: " + path.string());
    }
    return bytes;
}

} // namespace meshkit::io
