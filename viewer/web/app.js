import * as THREE from 'three';
import { OrbitControls } from 'three/addons/controls/OrbitControls.js';
import { LineSegments2 } from 'three/addons/lines/LineSegments2.js';
import { LineSegmentsGeometry } from 'three/addons/lines/LineSegmentsGeometry.js';
import { LineMaterial } from 'three/addons/lines/LineMaterial.js';
import { createWeldView } from './weld.js';
import { createProblemView } from './problems.js';
import { createSliceView } from './slice.js';

const view = document.getElementById('view');
const status = document.getElementById('status');
const reportEl = document.getElementById('report');
const selectionEl = document.getElementById('selection');
const layerInputs = [...document.querySelectorAll('#layers input')];

// Bundan yoğun mesh'te noktalar ve wireframe yüzeyi kapattığı için kapalı başlar.
const POINTS_LIMIT = 50_000;
const EDGES_LIMIT = 100_000;
// Welding görünümünde gösterilen en çok yüz; daha büyük mesh'te seçili yüzün çevresi.
const WELD_FACES = 200;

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
  problemView?.dispose();
  problemView = null;
  closeWeld();
  closeSlice();
  weldButton.disabled = true;
  sliceButton.disabled = true;
  seedFace = 0;
  clearSelection();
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
  layers = { group, solid, wireframe, points, axes, grid, radius, position: data.positions, origin: data.origin, halfSize: data.halfSize, triangles: data.triangles };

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

// --- topoloji ve validation katmanları ---

const problemPanel = document.getElementById('problems');
let problemView = null;

function showProblems(problems) {
  if (!problems || !layers) return;
  problemView?.dispose();
  problemView = createProblemView(problems, {
    position: layers.position, triangles: layers.triangles, panel: problemPanel, render, format,
    focusFaces: (faces) => {
      closeWeld();
      const box = new THREE.Box3();
      const p = new THREE.Vector3();
      for (const f of faces) {
        for (let k = 0; k < 3; k++) {
          box.expandByPoint(p.fromArray(layers.position, layers.triangles[f * 3 + k] * 3));
        }
      }
      focusBox(box);
      render();
    },
  });
  layers.group.add(problemView.group);   // welding görünümü açıkken birlikte gizlenir
  render();
}

// --- welding ---

const weldButton = document.getElementById('weld');
const weldPanel = document.getElementById('welding');
let weldView = null;
let seedFace = 0;   // son seçilen yüz: büyük mesh'te welding bunun çevresinde gösterilir

function closeWeld() {
  if (!weldView) return;
  weldView.dispose();
  weldView = null;
  if (layers) layers.group.visible = true;
  weldButton.disabled = false;
  render();
}

function openWeld(region) {
  closeWeld();
  if (!region || !layers) return;
  closeSlice();
  clearSelection();
  layers.group.visible = false;
  weldButton.disabled = true;
  weldView = createWeldView(region, { scene, render, panel: weldPanel, format, onClose: closeWeld });
  focusBox(weldView.bounds);
  weldPanel.scrollIntoView({ block: 'nearest' });
}

weldButton.addEventListener('click', () =>
  worker?.postMessage({ type: 'weld', face: seedFace, maxFaces: WELD_FACES }));

// --- kesit ---

const sliceButton = document.getElementById('slice');
const slicePanel = document.getElementById('slicing');
let sliceView = null;

function openSlice() {
  closeWeld();
  if (sliceView || !layers) return;
  clearSelection();
  sliceButton.disabled = true;
  sliceView = createSliceView({
    scene, render, panel: slicePanel, format, layers,
    fileName: layers.fileName,
    request: (message) => worker?.postMessage({ type: 'slice', ...message }),
    onClose: closeSlice,
  });
  slicePanel.scrollIntoView({ block: 'nearest' });
}

function closeSlice() {
  if (!sliceView) return;
  sliceView.dispose();
  sliceView = null;
  sliceButton.disabled = !layers;
  render();
}

sliceButton.addEventListener('click', openSlice);

// --- seçim ---

let highlight = null;

function clearSelection() {
  selectionEl.replaceChildren();
  if (!highlight) return;
  highlight.traverse((o) => { o.geometry?.dispose(); o.material?.dispose(); });
  scene.remove(highlight);
  highlight = null;
  render();
}

// Ham indeks listesini kendi (indekssiz) konum dizisine açar.
function gather(indices) {
  const out = new Float32Array(indices.length * 3);
  indices.forEach((v, i) => out.set(layers.position.subarray(v * 3, v * 3 + 3), i * 3));
  return out;
}

function drawHighlight({ triangles, edges, points }) {
  highlight = new THREE.Group();
  const geometry = (indices) => new THREE.BufferGeometry()
    .setAttribute('position', new THREE.BufferAttribute(gather(indices), 3));
  if (triangles.length) {
    highlight.add(new THREE.Mesh(geometry(triangles), new THREE.MeshBasicMaterial({
      color: 0xff7043, side: THREE.DoubleSide, transparent: true, opacity: 0.6, depthWrite: false,
      polygonOffset: true, polygonOffsetFactor: -1, polygonOffsetUnits: -4,
    })));
  }
  // Kenar ve noktalar derinlik testi olmadan çizilir: arkada kalsa da görünür.
  if (edges.length) {
    const lines = new LineSegmentsGeometry().setPositions(gather(edges));
    highlight.add(new LineSegments2(lines,
      new LineMaterial({ color: 0xffffff, linewidth: 3, depthTest: false })));
  }
  if (points.length) {
    highlight.add(new THREE.Points(geometry(points),
      new THREE.PointsMaterial({ color: 0x40ffa0, size: 9, sizeAttenuation: false, depthTest: false })));
  }
  highlight.children.forEach((o, i) => { o.renderOrder = i + 1; o.frustumCulled = false; });
  scene.add(highlight);
}

// Kamerayı seçimin ortasına taşır, bakış yönünü korur.
function focusOn(indices) {
  if (!indices.length) return;
  focusBox(new THREE.Box3().setFromArray(gather(indices)), layers.radius * 0.3);
}

function focusBox(box, minDistance = 0) {
  const center = box.getCenter(new THREE.Vector3());
  const distance = Math.max(box.getSize(new THREE.Vector3()).length() * 1.8, minDistance);
  camera.position.sub(controls.target).setLength(distance).add(center);
  controls.target.copy(center);
  controls.update();
}

const LIST_LIMIT = 30;

function link(text, request) {
  const button = el('button', text, 'link');
  button.type = 'button';
  button.addEventListener('click', () => worker?.postMessage({ ...request, focus: true }));
  return button;
}

const elementLink = (element, id) => link(String(id), { type: 'inspect', element, id });

function links(element, ids) {
  const span = el('span');
  ids.slice(0, LIST_LIMIT).forEach((id, i) => span.append(i ? ', ' : '', elementLink(element, id)));
  if (ids.length > LIST_LIMIT) span.append(` … ${ids.length - LIST_LIMIT} more`);
  if (!ids.length) span.append('none');
  return span;
}

const vector = (v) => `(${v.map(format).join(', ')})`;

function selectionRows(info) {
  if (info.type === 'face') {
    return [
      ['Area', format(info.area)],
      ['Normal', info.normal ? vector(info.normal) : 'undefined (zero area)'],
      ['Collapsed by welding', info.collapsed ? 'yes' : 'no'],
      ['Vertices', links('vertex', info.vertices)],
      ['Raw vertices', info.rawVertices.join(', ')],
      ['Edges', links('edge', info.edges)],
      ...info.corners.map((c, i) => [`Corner ${i}`, vector(c)]),
    ];
  }
  if (info.type === 'edge') {
    const faces = el('span');
    info.uses.slice(0, LIST_LIMIT).forEach((u, i) => faces.append(i ? ', ' : '',
      elementLink('face', u.face), u.forward ? ' (a→b)' : ' (b→a)'));
    if (info.uses.length > LIST_LIMIT) faces.append(` … ${info.uses.length - LIST_LIMIT} more`);
    return [
      ['Kind', info.kind],
      ['Length', format(info.length)],
      ['Vertices a, b', links('vertex', info.vertices)],
      ['a', vector(info.ends[0])],
      ['b', vector(info.ends[1])],
      [`Faces (${info.uses.length})`, faces],
    ];
  }
  const raw = info.rawCopies;
  return [
    ['Position', vector(info.position)],
    [`Raw copies (${raw.length})`, raw.slice(0, LIST_LIMIT).join(', ') + (raw.length > LIST_LIMIT ? ' …' : '')],
    [`Faces (${info.faces.length})`, links('face', info.faces)],
    [`Edges (${info.edges.length})`, links('edge', info.edges)],
  ];
}

function select(info, focus) {
  clearSelection();
  if (!info) { render(); return; }
  if (info.type === 'face') seedFace = info.id;
  else if (info.type === 'edge') seedFace = info.uses[0]?.face ?? seedFace;
  else seedFace = info.faces[0] ?? seedFace;
  drawHighlight(info.draw);
  if (focus) focusOn(info.draw.points.length ? info.draw.points : info.draw.triangles);
  const list = el('dl');
  for (const [k, v] of selectionRows(info)) {
    const dd = el('dd');
    dd.append(v);
    list.append(el('dt', k), dd);
  }
  const title = info.type[0].toUpperCase() + info.type.slice(1);
  selectionEl.replaceChildren(el('h2', `${title} ${info.id}`), list);
  selectionEl.scrollIntoView({ block: 'nearest' });
  render();
}

// Sürükleme (kamera) ile tıklamayı (seçim) ayır.
const raycaster = new THREE.Raycaster();
let pressed = null;
renderer.domElement.addEventListener('pointerdown', (e) => {
  pressed = e.isPrimary && e.button === 0 ? [e.clientX, e.clientY] : null;
});
renderer.domElement.addEventListener('pointerup', (e) => {
  if (!pressed || !layers || !worker || weldView) return;
  if (Math.hypot(e.clientX - pressed[0], e.clientY - pressed[1]) > 5) return;
  const rect = renderer.domElement.getBoundingClientRect();
  raycaster.setFromCamera(new THREE.Vector2(
    ((e.clientX - rect.left) / rect.width) * 2 - 1,
    -((e.clientY - rect.top) / rect.height) * 2 + 1), camera);
  // Bütün üçgenleri tarar; yalnızca tıklamada çalışır (hover'da değil).
  const [hit] = raycaster.intersectObject(layers.solid);
  if (!hit) { clearSelection(); return; }
  const element = document.querySelector('#mode input:checked').value;
  worker.postMessage({ type: 'pick', element, face: hit.faceIndex, point: hit.point.toArray() });
});
window.addEventListener('keydown', (e) => { if (e.key === 'Escape') clearSelection(); });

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
  for (const issue of issues.slice(0, 20)) {
    const { kind, indices } = issue.location;
    const request = kind === 'edge' ? { type: 'edgeByVertices', vertices: indices }
      : kind === 'face' ? { type: 'inspect', element: 'face', id: indices[0] } : null;
    const item = el('li', request ? undefined : issue.message, issue.severity);
    if (request) item.append(link(issue.message, request));   // tıklayınca mesh üzerinde gösterir
    items.append(item);
  }
  if (issues.length > 20) items.append(el('li', `… ${issues.length - 20} more`));

  reportEl.replaceChildren(el('h2', 'Statistics (model units)'), list,
    ...(issues.length ? [el('h2', 'Issues'), items] : []));
}

let worker = null;
let generation = 0;   // geç gelen eski dosya sonucu yenisinin üstüne yazmasın

async function load(name, blobPromise) {
  const mine = ++generation;
  worker?.terminate();   // önceki dosyanın worker'ı ve WASM belleği bırakılır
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
    // Worker açık kalır: seçim sorguları aynı mesh'e sorulur.
    worker.onmessage = ({ data }) => {
      if (mine !== generation) return;
      if (data.type === 'info') { closeWeld(); select(data.info, data.focus); return; }
      if (data.type === 'weld') { openWeld(data.region); return; }
      if (data.type === 'slice') { sliceView?.update(data.slice, data.elapsedMs); return; }
      if (data.type === 'problems') { showProblems(data.problems); return; }
      if (data.error) { status.textContent = `Error: ${data.error}`; return; }
      show(data);
      layers.fileName = name;
      weldButton.disabled = false;
      sliceButton.disabled = false;
      worker.postMessage({ type: 'problems' });
      showReport(JSON.parse(data.reportJson));
      status.textContent = `Processed in ${Math.round(data.elapsedMs)} ms`;
    };
    worker.postMessage({ type: 'load', name, buffer }, [buffer]);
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
