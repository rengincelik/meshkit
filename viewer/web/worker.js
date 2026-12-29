// Core (WASM) burada çalışır; büyük dosyada arayüz donmaz. Her worker tek dosya tutar.
import createMeshkit from './meshkit.mjs';

let meshkit = null;

self.onmessage = async ({ data }) => {
  try {
    if (data.type === 'load') {
      meshkit = await createMeshkit();
      const t0 = performance.now();
      const scene = meshkit.buildScene(new Uint8Array(data.buffer), data.name);
      const transfer = scene.error
        ? []
        : [scene.positions.buffer, scene.triangles.buffer, scene.edges.buffer, scene.points.buffer];
      self.postMessage({ type: 'scene', ...scene, elapsedMs: performance.now() - t0 }, transfer);
      return;
    }
    if (data.type === 'problems') {
      self.postMessage({ type: 'problems', problems: meshkit.problems() });
      return;
    }
    if (data.type === 'weld') {
      self.postMessage({ type: 'weld', region: meshkit.weld(data.face, data.maxFaces) });
      return;
    }
    if (data.type === 'slice') {
      const t0 = performance.now();
      const slice = meshkit.slice(data.axis, data.value, data.fraction);
      self.postMessage({ type: 'slice', slice, elapsedMs: performance.now() - t0 });
      return;
    }
    let info = null;
    if (data.type === 'inspect') info = meshkit.inspect(data.element, data.id);
    else if (data.type === 'edgeByVertices') info = meshkit.inspectEdgeByVertices(...data.vertices);
    else if (data.type === 'pick') info = meshkit.pick(data.element, data.face, ...data.point);
    self.postMessage({ type: 'info', info, focus: data.focus });
  } catch (e) {
    // Bellek yetmezliği gibi durumlarda WASM modülü abort eder.
    self.postMessage({ type: 'error', error: `meshkit stopped: ${e.message ?? e}` });
  }
};
