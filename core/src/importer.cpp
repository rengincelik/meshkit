#include "meshkit/io/importer.hpp"

#include <algorithm>
#include <cctype>

#include "io_util.hpp"
#include "meshkit/io/obj_importer.hpp"
#include "meshkit/io/stl_importer.hpp"

namespace meshkit {
namespace {

const StlImporter kStl;
const ObjImporter kObj;
const IMeshImporter* const kImporters[] = {&kStl, &kObj};

std::string lowerExtension(const std::filesystem::path& path) {
    std::string ext = path.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return ext;
}

} // namespace

Result<TriangleMesh> IMeshImporter::load(const std::filesystem::path& path) const {
    auto bytes = io::readFileBytes(path);
    if (!bytes) return tl::unexpected(bytes.error());
    return parse(*bytes);
}

Result<TriangleMesh> StlImporter::parse(std::string_view bytes) const { return parseStl(bytes); }

Result<TriangleMesh> ObjImporter::parse(std::string_view bytes) const { return parseObj(bytes); }

const IMeshImporter* findImporter(const std::filesystem::path& path) {
    const std::string ext = lowerExtension(path);
    for (const IMeshImporter* importer : kImporters) {
        for (const std::string& e : importer->extensions()) {
            if (e == ext) return importer;
        }
    }
    return nullptr;
}

std::vector<std::string> supportedExtensions() {
    std::vector<std::string> out;
    for (const IMeshImporter* importer : kImporters) {
        for (const std::string& e : importer->extensions()) out.push_back(e);
    }
    return out;
}

Result<TriangleMesh> loadMesh(const std::filesystem::path& path) {
    const IMeshImporter* importer = findImporter(path);
    if (!importer) {
        std::string list;
        for (const std::string& e : supportedExtensions()) {
            if (!list.empty()) list += ", ";
            list += e;
        }
        const std::string ext = path.extension().string();
        return fail(ErrorCode::UnsupportedFormat,
                    "Unsupported file type " + (ext.empty() ? std::string("(no extension)") : "'" + ext + "'") +
                        " for " + path.string() + " (supported: " + list + ")");
    }
    return importer->load(path);
}

} // namespace meshkit
