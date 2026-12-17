#pragma once
#include <string>
#include <utility>
#include <tl/expected.hpp>   // C++23'te: <expected> ve std::expected

namespace meshkit {

enum class ErrorCode {
    FileNotFound,
    FileReadFailed,
    UnsupportedFormat,
    MalformedFile,
    EmptyMesh,
    Cancelled,
    InvalidArgument,   // komut satırı argümanı geçersiz (yalnızca CLI kullanır)
    Internal
};

struct Error {
    ErrorCode code;
    std::string message;
};

template <class T>
using Result = tl::expected<T, Error>;

inline tl::unexpected<Error> fail(ErrorCode c, std::string msg) {
    return tl::unexpected<Error>(Error{c, std::move(msg)});
}

} // namespace meshkit
