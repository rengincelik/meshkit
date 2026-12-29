// Core (WASM) burada çalışır; büyük dosyada arayüz donmaz.
import createMeshkit from './meshkit.mjs';

self.onmessage = async ({ data: { name, buffer } }) => {
  try {
    const meshkit = await createMeshkit();
    const t0 = performance.now();
    const scene = meshkit.buildScene(new Uint8Array(buffer), name);
    scene.elapsedMs = performance.now() - t0;
    const transfer = scene.error
      ? []
      : [scene.positions.buffer, scene.triangles.buffer, scene.edges.buffer, scene.points.buffer];
    self.postMessage(scene, transfer);
  } catch (e) {
    // Bellek yetmezliği gibi durumlarda WASM modülü abort eder.
    self.postMessage({ error: `meshkit stopped: ${e.message ?? e}` });
  }
};
