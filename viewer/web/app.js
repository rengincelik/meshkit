import * as THREE from 'three';
import { OrbitControls } from 'three/addons/controls/OrbitControls.js';

const view = document.getElementById('view');
const status = document.getElementById('status');
const reportEl = document.getElementById('report');
const layerInputs = [...document.querySelectorAll('#layers input')];

// Bundan yoğun mesh'te noktalar ve wireframe yüzeyi kapattığı için kapalı başlar.
const POINTS_LIMIT = 50_000;
const EDGES_LIMIT = 100_000;

const renderer = new THREE.WebGLRenderer({ antialias: true });
renderer.setPixelRatio(window.devicePixelRatio);
view.appendChild(renderer.domElement);

const scene = new THREE.Scene();
scene.background = new THREE.Color(0x15171a);
const camera = new THREE.PerspectiveCamera(40, 1, 0.01, 100);
camera.up.set(0, 0, 1);   // STL dosyalarında genelde Z yukarıdır
const headlight = new THREE.DirectionalLight(0xffffff, 1.6);
headlight.position.set(0.5, 0.8, 1);
camera.add(headlight);
scene.add(camera, new THREE.HemisphereLight(0xffffff, 0x333340, 1.2));

const controls = new OrbitControls(camera, renderer.domElement);
// Sürekli döngü yok: yalnızca bir şey değişince çizilir.
let queued = false;
function render() {
  if (queued) return;
  queued = true;
  requestAnimationFrame(() => { queued = false; renderer.render(scene, camera); });
}
controls.addEventListener('change', render);

new ResizeObserver(() => {
  const { clientWidth: w, clientHeight: h } = view;
  renderer.setSize(w, h);
  camera.aspect = w / h;
  camera.updateProjectionMatrix();
  render();
}).observe(view);

let layers = null;   // { group, solid, wireframe, points, axes, grid, radius }

function disposeLayers() {
  if (!layers) return;
  layers.group.traverse((o) => { o.geometry?.dispose(); o.material?.dispose(); });
  scene.remove(layers.group);
  layers = null;
}

function show(data) {
  disposeLayers();
  // Üç katman aynı konum tamponunu paylaşır, yalnızca indeksleri farklıdır.
  const position = new THREE.BufferAttribute(data.positions, 3);
  const geometry = (indices) => {
    const g = new THREE.BufferGeometry();
    g.setAttribute('position', position);
    g.setIndex(new THREE.BufferAttribute(indices, 1));
    return g;
  };

  const [hx, hy, hz] = data.halfSize;
  const radius = Math.hypot(hx, hy, hz) || 1;

  const solid = new THREE.Mesh(geometry(data.triangles), new THREE.MeshStandardMaterial({
    color: 0x8fa9c4, flatShading: true, side: THREE.DoubleSide, roughness: 0.75,
    polygonOffset: true, polygonOffsetFactor: 1, polygonOffsetUnits: 1,
  }));
  const wireframe = new THREE.LineSegments(geometry(data.edges),
    new THREE.LineBasicMaterial({ color: 0x0d0f12 }));
  const points = new THREE.Points(geometry(data.points),
    new THREE.PointsMaterial({ color: 0xffd54f, size: 5, sizeAttenuation: false }));

  const axes = new THREE.AxesHelper(radius * 0.6);
  axes.position.set(-hx, -hy, -hz);   // bbox'ın en küçük köşesi
  const grid = new THREE.GridHelper(radius * 4, 20, 0x4a505a, 0x2a2e35);
  grid.rotation.x = Math.PI / 2;      // GridHelper XZ'de gelir, XY'ye çevrilir
  grid.position.z = -hz - radius * 1e-2;   // alt yüzün içinden görünmesin

  const group = new THREE.Group();
  group.add(solid, wireframe, points, axes, grid);
  scene.add(group);
  layers = { group, solid, wireframe, points, axes, grid, radius };

  for (const input of layerInputs) {
    if (input.name === 'points') input.checked = data.points.length <= POINTS_LIMIT;
    if (input.name === 'wireframe') input.checked = data.edges.length / 2 <= EDGES_LIMIT;
    layers[input.name].visible = input.checked;
  }
  fit();
}

function fit() {
  if (!layers) return;
  const r = layers.radius;
  // Dar ekranda yatay görüş açısı daha küçüktür.
  const half = THREE.MathUtils.degToRad(camera.fov / 2);
  const minHalf = Math.atan(Math.tan(half) * Math.min(1, camera.aspect));
  const distance = r / Math.sin(minHalf) * 1.1;
  camera.position.set(1, -1.3, 0.9).setLength(distance);
  camera.near = r / 100;   // çok küçük near, derinlik hassasiyetini bozar
  camera.far = r * 100;
  camera.updateProjectionMatrix();
  controls.target.set(0, 0, 0);
  controls.update();
  render();
}

const format = (x) => (x === null ? 'n/a' : Number(x.toPrecision(7)).toLocaleString('en-US', { maximumFractionDigits: 20 }));

function el(tag, text, className) {
  const node = document.createElement(tag);
  if (text !== undefined) node.textContent = text;   // dosya adı ve mesajlar HTML olarak yorumlanmaz
  if (className) node.className = className;
  return node;
}

function showReport(report) {
  const results = Object.fromEntries(report.results.map((r) => [r.analysisName, r]));
  const metrics = Object.fromEntries(report.results.flatMap((r) => r.metrics).map((m) => [m.name, m.value]));
  const rows = [
    ['File', report.subject],
    ['Triangles', format(metrics.face_count)],
    ['Vertices (raw)', format(metrics.vertex_count)],
    ['Vertices (welded)', format(metrics.welded_vertex_count)],
    ['Edges', format(metrics.edge_count)],
    ['Size', ['x', 'y', 'z'].map((a) => format(metrics[`bbox_size_${a}`])).join(' × ')],
    ['Surface area', format(metrics.surface_area)],
    ['Volume', 'signed_volume' in metrics ? format(metrics.signed_volume) : 'not reported'],
    ['Components', format(metrics.component_count)],
    ['Validation', results.validation.status],
  ];
  const list = el('dl');
  for (const [k, v] of rows) list.append(el('dt', k), el('dd', v));

  const issues = report.results.flatMap((r) => r.issues);
  const items = el('ul');
  for (const issue of issues.slice(0, 20)) items.append(el('li', issue.message, issue.severity));
  if (issues.length > 20) items.append(el('li', `… ${issues.length - 20} more`));

  reportEl.replaceChildren(el('h2', 'Statistics (model units)'), list,
    ...(issues.length ? [el('h2', 'Issues'), items] : []));
}

let worker = null;
let generation = 0;   // geç gelen eski dosya sonucu yenisinin üstüne yazmasın

async function load(name, blobPromise) {
  const mine = ++generation;
  worker?.terminate();   // önceki iş iptal edilir, WASM belleği de geri verilir
  worker = null;
  status.textContent = `Loading ${name}…`;
  reportEl.replaceChildren();
  disposeLayers();
  render();
  document.getElementById('hint').hidden = true;
  try {
    const buffer = await (await blobPromise).arrayBuffer();
    if (mine !== generation) return;
    worker = new Worker(new URL('worker.js', import.meta.url), { type: 'module' });
    worker.onerror = (e) => { status.textContent = `Error: ${e.message || 'worker failed to start'}`; };
    worker.onmessage = ({ data }) => {
      if (mine !== generation) return;
      worker.terminate();
      if (data.error) { status.textContent = `Error: ${data.error}`; return; }
      show(data);
      showReport(JSON.parse(data.reportJson));
      status.textContent = `Processed in ${Math.round(data.elapsedMs)} ms`;
    };
    worker.postMessage({ name, buffer }, [buffer]);
  } catch (e) {
    status.textContent = `Error: ${e.message}`;
  }
}

const loadFile = (file) => file && load(file.name, Promise.resolve(file));

document.getElementById('file').addEventListener('change', (e) => {
  loadFile(e.target.files[0]);
  e.target.value = '';   // aynı dosya yeniden seçilebilsin
});
for (const button of document.querySelectorAll('[data-sample]')) {
  button.addEventListener('click', () => {
    const name = button.dataset.sample;
    load(name, fetch(`samples/${name}`).then((r) => {
      if (!r.ok) throw new Error(`cannot fetch sample (${r.status})`);
      return r.blob();
    }));
  });
}
// Dosya pencerenin herhangi bir yerine bırakılabilir; tarayıcı onu açmaya çalışmaz.
window.addEventListener('dragover', (e) => { e.preventDefault(); view.classList.add('dragging'); });
window.addEventListener('dragleave', (e) => { if (!e.relatedTarget) view.classList.remove('dragging'); });
window.addEventListener('drop', (e) => {
  e.preventDefault();
  view.classList.remove('dragging');
  loadFile(e.dataTransfer.files[0]);
});
for (const input of layerInputs) {
  input.addEventListener('change', () => {
    if (layers) layers[input.name].visible = input.checked;
    render();
  });
}
document.getElementById('fit').addEventListener('click', fit);
