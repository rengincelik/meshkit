#pragma once
#include <functional>
#include <stop_token>
#include <string>

#include "meshkit/mesh/topology.hpp"
#include "meshkit/mesh/triangle_mesh.hpp"
#include "meshkit/report/analysis_result.hpp"
#include "meshkit/report/result.hpp"

namespace meshkit {

// 0.0 .. 1.0 arası ilerleme. Worker thread'den çağrılabilir; UI'a taşımak çağıranın işi.
using ProgressCallback = std::function<void(double)>;

// Bir analizin girdisi. Mesh ve topoloji salt okunur; analiz hiçbirini değiştirmez.
// İptal ve ilerleme baştan arayüzde: viewer'da std::jthread'in stop_token'ı buraya bağlanır,
// CLI'da ikisi de boş bırakılır.
struct AnalysisContext {
    const TriangleMesh& mesh;
    const MeshTopology& topology;
    std::stop_token stop{};
    ProgressCallback progress{};

    bool cancelled() const { return stop.stop_requested(); }
    void reportProgress(double fraction) const {
        if (progress) progress(fraction);
    }
};

class IAnalysis {
public:
    virtual ~IAnalysis() = default;
    virtual std::string name() const = 0;
    // İptalde ErrorCode::Cancelled döner. Mesh sorunlu olsa bile mümkünse sonuç + Issue döner,
    // Error yalnızca analizin hiç çalışamadığı durumlar için.
    virtual Result<AnalysisResult> run(const AnalysisContext& ctx) const = 0;
};

} // namespace meshkit
