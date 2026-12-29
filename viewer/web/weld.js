// Welding görünümü. Kararlar core'dan gelir (viewer/src/weld.cpp); burada yalnızca oynatılır.
import * as THREE from 'three';

const SHRINK = 0.7;   // başlangıçta üçgenler merkezlerine doğru küçültülür: her köşe ayrı görünür
const COLORS = { pending: [1, 0.84, 0.31], created: [0.25, 1, 0.63], merged: [1, 0.44, 0.26] };

export function createWeldView(region, { scene, render, panel, format, onClose }) {
  const { steps, triangles, origin } = region;
  const n = steps.length;
  const local = (p) => new THREE.Vector3(p[0] - origin[0], p[1] - origin[1], p[2] - origin[2]);
  const targets = steps.map((s) => local(s.target));
  const originals = steps.map((s) => local(s.position));

  // Ayrık konum: vertex'in kullanıldığı üçgenlerde küçültülmüş köşelerinin ortalaması.
  const sums = originals.map(() => new THREE.Vector3());
  const uses = new Array(n).fill(0);
  for (const t of triangles) {
    const c = t.reduce((sum, i) => sum.add(originals[i]), new THREE.Vector3()).divideScalar(3);
    for (const i of t) {
      sums[i].add(originals[i].clone().sub(c).multiplyScalar(SHRINK).add(c));
      uses[i] += 1;
    }
  }
  const exploded = sums.map((s, i) => (uses[i] ? s.divideScalar(uses[i]) : originals[i].clone()));

  const position = new THREE.BufferAttribute(new Float32Array(n * 3), 3);
  const color = new THREE.BufferAttribute(new Float32Array(n * 3), 3);
  const geometry = (index) => {
    const g = new THREE.BufferGeometry().setAttribute('position', position).setAttribute('color', color);
    if (index) g.setIndex(index);
    return g;
  };
  const group = new THREE.Group();
  const faces = new THREE.Mesh(geometry(triangles.flat()), new THREE.MeshStandardMaterial({
    color: 0x8fa9c4, flatShading: true, side: THREE.DoubleSide, transparent: true, opacity: 0.55,
    depthWrite: false,
  }));
  const outlines = new THREE.LineSegments(
    geometry(triangles.flatMap(([a, b, c]) => [a, b, b, c, c, a])),
    new THREE.LineBasicMaterial({ color: 0xc8d4e0 }));
  const points = new THREE.Points(geometry(),
    new THREE.PointsMaterial({ vertexColors: true, size: 8, sizeAttenuation: false, depthTest: false }));
  const marker = new THREE.Points(new THREE.BufferGeometry().setFromPoints([new THREE.Vector3()]),
    new THREE.PointsMaterial({ color: 0xffffff, size: 14, sizeAttenuation: false, depthTest: false }));
  const path = new THREE.Line(new THREE.BufferGeometry().setFromPoints([new THREE.Vector3(), new THREE.Vector3()]),
    new THREE.LineBasicMaterial({ color: 0xffffff, depthTest: false }));
  group.add(faces, outlines, path, points, marker);
  group.children.forEach((o, i) => { o.frustumCulled = false; o.renderOrder = i; });
  scene.add(group);

  // done: işlenmiş adım sayısı. moving: done numaralı adımın animasyondaki oranı (0..1).
  let done = 0;
  let moving = 0;
  let playing = false;
  let frame = 0;
  let last = 0;

  function draw() {
    const p = new THREE.Vector3();
    for (let i = 0; i < n; i++) {
      const t = i < done ? 1 : i === done ? moving : 0;
      p.lerpVectors(exploded[i], targets[i], t);
      position.setXYZ(i, p.x, p.y, p.z);
      color.setXYZ(i, ...(i >= done ? COLORS.pending : steps[i].creates ? COLORS.created : COLORS.merged));
    }
    position.needsUpdate = true;
    color.needsUpdate = true;
    // İşaretçi: hareket eden adım, duruyorsa son işlenen adım.
    const i = moving > 0 ? done : done - 1;
    marker.visible = path.visible = i >= 0;
    if (i >= 0) {
      marker.position.fromBufferAttribute(position, i);
      path.geometry.setFromPoints([exploded[i], targets[i]]);
    }
    render();
  }

  // --- panel ---
  const el = (tag, text) => {
    const node = document.createElement(tag);
    if (text !== undefined) node.textContent = text;
    return node;
  };
  const button = (text, onClick) => {
    const b = el('button', text);
    b.type = 'button';
    b.addEventListener('click', onClick);
    return b;
  };
  const playButton = button('Play', () => (playing ? pause() : play()));
  const slider = el('input');
  Object.assign(slider, { type: 'range', min: 0, max: n, step: 1, value: 0 });
  slider.setAttribute('aria-label', 'Welding step');
  slider.addEventListener('input', () => { pause(); goTo(Number(slider.value)); });
  const speed = el('select');
  speed.setAttribute('aria-label', 'Speed');
  for (const [value, text] of [[1, '1 step/s'], [4, '4 steps/s'], [20, '20 steps/s'], [100, '100 steps/s']]) {
    speed.append(new Option(text, value, value === 4, value === 4));
  }
  const controls = el('div');
  controls.className = 'row';
  controls.append(playButton, button('Prev', () => { pause(); goTo(done - 1); }),
    button('Next', () => { pause(); goTo(done + 1); }), speed, button('Close', onClose));
  const info = el('div');

  const vector = (v) => `(${v.map(format).join(', ')})`;
  function rows(pairs) {
    const list = el('dl');
    for (const [k, v] of pairs) list.append(el('dt', k), el('dd', v));
    return list;
  }

  function describe() {
    const merged = steps.slice(0, done).filter((s) => !s.creates).length;
    const summary = rows([
      ['Step', `${done} / ${n}`],
      ['Tolerance', format(region.tolerance)],
      ['Welded vertices so far', String(done - merged)],
      ['Merged so far', String(merged)],
    ]);
    const parts = [summary];
    if (done > 0) {
      const s = steps[done - 1];
      const action = s.creates ? `creates welded vertex ${s.welded}`
        : `merges into welded vertex ${s.welded} (raw ${s.representative})`;
      const detail = [['Raw vertex', String(s.rawVertex)], ['Position', vector(s.position)], ['Action', action]];
      if (!s.creates) detail.push(['Distance', `${format(s.distance)} ≤ tolerance`]);
      else if (s.nearest !== null) {
        detail.push(['Nearest earlier', `welded ${s.nearest}, ${format(s.nearestDistance)} > tolerance`]);
      }
      const table = steps.slice(Math.max(0, done - 6), done)
        .map((t) => [`weldedIndex[${t.rawVertex}]`, `${t.welded}${t.creates ? ' (new)' : ''}`]);
      parts.push(el('h2', 'This step'), rows(detail), el('h2', 'Table being built'), rows(table));
    }
    info.replaceChildren(...parts);
  }

  function update() {
    slider.value = done;
    playButton.textContent = playing ? 'Pause' : 'Play';
    describe();
    draw();
  }

  function goTo(step) {
    done = Math.max(0, Math.min(n, step));
    moving = 0;
    update();
  }

  function tick(now) {
    if (!playing) return;
    moving += Math.min(now - last, 100) / 1000 * Number(speed.value);
    last = now;
    if (moving >= 1) {
      const whole = Math.floor(moving);
      done = Math.min(n, done + whole);
      moving -= whole;
      if (done === n) { playing = false; moving = 0; }
      update();
    } else {
      draw();
    }
    if (playing) frame = requestAnimationFrame(tick);
  }

  function play() {
    if (done === n) done = 0;
    playing = true;
    last = performance.now();
    update();
    frame = requestAnimationFrame(tick);
  }

  function pause() {
    if (!playing) return;
    playing = false;
    moving = 0;
    cancelAnimationFrame(frame);
    update();
  }

  const scope = region.wholeMesh ? 'the whole mesh'
    : `${triangles.length} faces around the selected one`;
  const note = el('p', `buildTopology visits raw vertices in order. A vertex within the tolerance of an `
    + `existing welded vertex joins it, otherwise it creates a new one. Coordinates are never moved or `
    + `averaged. Showing ${scope}; triangles are shrunk at the start so that every corner is visible.`);
  panel.replaceChildren(el('h2', 'Vertex welding'), note, controls, slider, info);
  update();

  return {
    bounds: new THREE.Box3().setFromPoints([...exploded, ...originals]),
    dispose() {
      playing = false;
      cancelAnimationFrame(frame);
      group.traverse((o) => { o.geometry?.dispose(); o.material?.dispose(); });
      scene.remove(group);
      panel.replaceChildren();
    },
  };
}
