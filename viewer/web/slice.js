// Kesit görünümü. Kesiti core'daki sliceMesh yapar (viewer/src/slice.cpp); burada düzlem,
// kesilen üçgenler, parçalar ve konturlar çizilip adım adım oynatılır.
import * as THREE from 'three';
import { LineSegments2 } from 'three/addons/lines/LineSegments2.js';
import { LineSegmentsGeometry } from 'three/addons/lines/LineSegmentsGeometry.js';
import { LineMaterial } from 'three/addons/lines/LineMaterial.js';

const AXES = ['x', 'y', 'z'];
const SWEEP_STEPS = 200;     // taramada düzlemin aralık boyunca durak sayısı
const SWEEP_DELAY = 50;      // ms

export function createSliceView({ scene, render, panel, format, layers, fileName, request, onClose }) {
  const { origin, position, triangles, halfSize } = layers;
  const group = new THREE.Group();   // düzlem
  const cut = new THREE.Group();     // her kesitte yeniden kurulur
  scene.add(group, cut);

  // Kesit görünsün diye yüzey saydamlaşır; kapatınca geri alınır.
  const solid = layers.solid.material;
  Object.assign(solid, { transparent: true, opacity: 0.18, depthWrite: false });
  solid.needsUpdate = true;

  const plane = new THREE.Mesh(new THREE.PlaneGeometry(1, 1), new THREE.MeshBasicMaterial({
    color: 0x64b5f6, side: THREE.DoubleSide, transparent: true, opacity: 0.18, depthWrite: false,
  }));
  group.add(plane);

  let data = null;      // son kesit
  let done = 0;         // gösterilen adım: önce parçalar, sonra konturlar
  let playing = false;
  let sweeping = false;
  let frame = 0;
  let timer = 0;
  let pending = false;  // worker'da bir istek var
  let wanted = null;    // o sırada istenen en son konum
  let fraction = 0.5;
  let parts = null;     // çizim nesneleri

  const segmentCount = () => data?.segmentFaces.length ?? 0;
  const loopCount = () => data?.loopAreas.length ?? 0;
  const total = () => segmentCount() + loopCount();

  // Slider hızlı oynatılırken istekler birikmesin: aynı anda bir istek, sonra en sonuncusu.
  function ask(value, isFraction) {
    wanted = { axis: Number(axis.value), value, fraction: isFraction };
    send();
  }
  function send() {
    if (pending || !wanted) return;
    pending = true;
    request(wanted);
    wanted = null;
  }

  // --- çizim ---
  const point = (i, out) => {
    for (let k = 0; k < 3; k++) out.push(data.points[i * 3 + k] - origin[k]);
  };

  function clearCut() {
    cut.traverse((o) => { o.geometry?.dispose(); o.material?.dispose(); });
    cut.clear();
    parts = null;
  }

  // Çizgi ve noktalar da saydam geçişte çizilir; yoksa düzlem rengini boyar.
  function lines(color, width, values) {
    const geometry = new LineSegmentsGeometry();
    if (values.length) geometry.setPositions(values);
    const object = new LineSegments2(geometry,
      new LineMaterial({ color, linewidth: width, depthTest: false, transparent: true }));
    object.visible = values.length > 0;
    return object;
  }

  function dots(color, size, values) {
    const geometry = new THREE.BufferGeometry()
      .setAttribute('position', new THREE.Float32BufferAttribute(values, 3));
    return new THREE.Points(geometry,
      new THREE.PointsMaterial({ color, size, sizeAttenuation: false, depthTest: false, transparent: true }));
  }

  function build() {
    clearCut();
    const corners = [];
    const segments = [];
    const used = [0];   // k parça sonunda kaç kesişim noktası bulunmuş olur
    data.segmentFaces.forEach((f, s) => {
      for (let k = 0; k < 3; k++) {
        const v = triangles[f * 3 + k];
        corners.push(...position.subarray(v * 3, v * 3 + 3));
      }
      const [a, b] = data.segmentPoints.subarray(s * 2, s * 2 + 2);
      point(a, segments);
      point(b, segments);
      used.push(Math.max(used[s], a + 1, b + 1));
    });

    const loops = [];
    const loopEnd = [0];   // k kontur sonunda kaç doğru parçası çizilir
    for (let i = 0; i < loopCount(); i++) {
      const ids = data.loopPoints.subarray(data.loopOffsets[i], data.loopOffsets[i + 1]);
      ids.forEach((id, k) => { point(id, loops); point(ids[(k + 1) % ids.length], loops); });
      loopEnd.push(loopEnd[i] + ids.length);
    }

    const all = [];
    for (let i = 0; i < data.points.length / 3; i++) point(i, all);
    const open = [];
    for (const i of data.openPoints) point(i, open);

    const faces = new THREE.Mesh(
      new THREE.BufferGeometry().setAttribute('position', new THREE.Float32BufferAttribute(corners, 3)),
      new THREE.MeshBasicMaterial({
        color: 0x64b5f6, side: THREE.DoubleSide, transparent: true, opacity: 0.3, depthWrite: false,
      }));
    parts = {
      segments, used, loopEnd,
      faces,
      found: lines(0xffd54f, 2, segments),
      loops: lines(0x40ffa0, 4, loops),
      current: lines(0xffffff, 6, segments.slice(0, 6)),
      points: dots(0xffd54f, 5, all),
      open: dots(0xff5252, 12, open),
    };
    cut.add(parts.faces, parts.found, parts.loops, parts.current, parts.points, parts.open);
    cut.children.forEach((o, i) => { o.renderOrder = i + 1; o.frustumCulled = false; });
  }

  function draw() {
    if (!parts) return;
    const s = Math.min(done, segmentCount());
    const l = done - s;
    parts.faces.geometry.setDrawRange(0, s * 3);
    parts.found.geometry.instanceCount = s;
    parts.loops.geometry.instanceCount = parts.loopEnd[l];
    parts.points.geometry.setDrawRange(0, parts.used[s]);
    parts.open.visible = s === segmentCount();
    parts.current.visible = done > 0 && done <= segmentCount() && done < total();
    if (parts.current.visible) {
      parts.current.geometry.setPositions(parts.segments.slice((done - 1) * 6, done * 6));
    }
    render();
  }

  function placePlane() {
    const k = data.axis;
    const size = halfSize.map((h) => Math.max(h, layers.radius * 0.05) * 2.3);
    plane.rotation.set(0, 0, 0);
    // PlaneGeometry XY'de gelir; X ve Y kesiti için döndürülür.
    if (k === 0) { plane.rotation.y = Math.PI / 2; plane.scale.set(size[2], size[1], 1); }
    else if (k === 1) { plane.rotation.x = Math.PI / 2; plane.scale.set(size[0], size[2], 1); }
    else plane.scale.set(size[0], size[1], 1);
    plane.position.set(0, 0, 0);
    plane.position.setComponent(k, data.offset - origin[k]);
  }

  // --- panel ---
  const el = (tag, text, className) => {
    const node = document.createElement(tag);
    if (text !== undefined) node.textContent = text;
    if (className) node.className = className;
    return node;
  };
  const button = (text, onClick) => {
    const b = el('button', text);
    b.type = 'button';
    b.addEventListener('click', onClick);
    return b;
  };
  const row = (...children) => {
    const div = el('div', undefined, 'row');
    div.append(...children);
    return div;
  };
  function rows(pairs) {
    const list = el('dl');
    for (const [k, v] of pairs) list.append(el('dt', k), el('dd', v));
    return list;
  }
  const range = (label, max, value) => {
    const input = el('input');
    Object.assign(input, { type: 'range', min: 0, max, step: 1, value });
    input.setAttribute('aria-label', label);
    return input;
  };

  const axis = el('select');
  axis.setAttribute('aria-label', 'Slicing axis');
  AXES.forEach((a, i) => axis.append(new Option(`${a.toUpperCase()} axis`, i, i === 2, i === 2)));
  const exact = el('input');
  Object.assign(exact, { type: 'number', step: 'any' });
  exact.setAttribute('aria-label', 'Plane position');
  const offset = range('Plane position', 1000, 500);
  const step = range('Slicing step', 0, 0);
  const speed = el('select');
  speed.setAttribute('aria-label', 'Speed');
  for (const [value, text] of [[4, '4 steps/s'], [20, '20 steps/s'], [100, '100 steps/s'], [1000, '1000 steps/s']]) {
    speed.append(new Option(text, value, value === 4, value === 4));
  }
  const sweepButton = button('Sweep plane', () => (sweeping ? stopSweep() : startSweep()));
  const playButton = button('Play', () => (playing ? pause() : play()));
  const info = el('div');

  axis.addEventListener('change', () => { stopSweep(); ask(fraction, true); });
  offset.addEventListener('input', () => { stopSweep(); fraction = offset.value / 1000; ask(fraction, true); });
  exact.addEventListener('change', () => {
    stopSweep();
    if (exact.value !== '') ask(Number(exact.value), false);
  });
  step.addEventListener('input', () => { pause(); goTo(Number(step.value)); });

  function describe() {
    if (!data) return;
    const out = [];
    const a = AXES[data.axis];
    out.push(rows([
      ['Plane', `${a} = ${format(data.offset)}`],
      [`Mesh ${a} range`, `${format(data.min)} … ${format(data.max)}`],
      ['Crossed triangles', format(segmentCount())],
      ['Crossing points', format(data.points.length / 3)],
      ['Outlines', data.error ? 'not produced' : format(loopCount())],
      ['Step', `${format(done)} / ${format(total())}`],
      ['Time', `${format(Math.round(data.elapsedMs))} ms`],
    ]));
    if (data.error) {
      out.push(el('p', `sliceMesh returns an error: ${data.error}. The segments are shown; `
        + `${data.openPoints.length} red point(s) do not join exactly two segments.`, 'error'));
    } else if (!segmentCount()) {
      out.push(el('p', 'The plane does not cross any triangle. A vertex exactly on the plane counts as above it.'));
    }
    if (done > 0 && done <= segmentCount()) {
      const s = done - 1;
      out.push(el('h2', `This step: triangle ${data.segmentFaces[s]}`));
      for (const i of data.segmentPoints.subarray(s * 2, s * 2 + 2)) {
        const [da, db] = data.distances.subarray(i * 2, i * 2 + 2);
        out.push(rows([
          ['Edge a–b', `${data.edgeVertices[i * 2]} – ${data.edgeVertices[i * 2 + 1]}`],
          ['da, db', `${format(da)}, ${format(db)}`],
          ['t = da / (da − db)', format(da / (da - db))],
          ['Point', `(${Array.from(data.points.subarray(i * 3, i * 3 + 3), format).join(', ')})`],
        ]), el('p'));
      }
    } else if (done > segmentCount()) {
      const l = done - segmentCount() - 1;
      out.push(el('h2', `This step: outline ${l + 1}`), rows([
        ['Segments', format(data.loopOffsets[l + 1] - data.loopOffsets[l])],
        ['Enclosed area', format(data.loopAreas[l])],
        ['Length', format(data.loopLengths[l])],
      ]));
    }
    out.push(el('h2', 'Same cut on the command line'),
      el('code', `meshcheck ${fileName} --slice ${a}=${data.offset} --slice-out outline.txt`));
    info.replaceChildren(...out);
  }

  function show() {
    step.value = done;
    playButton.textContent = playing ? 'Pause' : 'Play';
    sweepButton.textContent = sweeping ? 'Stop sweep' : 'Sweep plane';
    describe();
    draw();
  }

  function goTo(value) {
    done = Math.max(0, Math.min(total(), value));
    show();
  }

  let last = 0;
  let carry = 0;
  function tick(now) {
    if (!playing) return;
    carry += Math.min(now - last, 100) / 1000 * Number(speed.value);
    last = now;
    if (carry >= 1) {
      const whole = Math.floor(carry);
      carry -= whole;
      done = Math.min(total(), done + whole);
      if (done === total()) playing = false;
      show();
    }
    if (playing) frame = requestAnimationFrame(tick);
  }

  function play() {
    stopSweep();
    if (done >= total()) done = 0;
    playing = true;
    carry = 0;
    last = performance.now();
    show();
    frame = requestAnimationFrame(tick);
  }

  function pause() {
    if (!playing) return;
    playing = false;
    cancelAnimationFrame(frame);
    show();
  }

  function startSweep() {
    pause();
    sweeping = true;
    if (fraction >= 1) fraction = 0;
    ask(fraction, true);
    show();
  }

  function stopSweep() {
    if (!sweeping) return;
    sweeping = false;
    clearTimeout(timer);
    show();
  }

  panel.replaceChildren(el('h2', 'Slicing'),
    el('p', 'Each triangle with vertices on both sides of the plane gives one segment: two of its edges '
      + 'are crossed. Segments share a point when they share an edge, so they are chained into outlines '
      + 'without any distance tolerance.'),
    row(axis, sweepButton, button('Close', onClose)), offset,
    row(exact),
    el('label', 'Algorithm steps'), step,
    row(playButton, button('Prev', () => { pause(); goTo(done - 1); }),
      button('Next', () => { pause(); goTo(done + 1); }), speed),
    info);
  ask(fraction, true);

  return {
    update(slice, elapsedMs) {
      pending = false;
      if (!slice) return;
      data = { ...slice, elapsedMs };
      fraction = data.max > data.min
        ? Math.max(0, Math.min(1, (data.offset - data.min) / (data.max - data.min))) : 0.5;
      offset.value = Math.round(fraction * 1000);
      if (document.activeElement !== exact) exact.value = data.offset;
      playing = false;
      cancelAnimationFrame(frame);
      step.max = total();
      done = total();   // yeni kesit tam görünür; Play baştan oynatır
      build();
      placePlane();
      show();
      if (wanted) { send(); return; }
      if (!sweeping) return;
      if (fraction >= 1) { stopSweep(); return; }
      timer = setTimeout(() => ask(Math.min(1, fraction + 1 / SWEEP_STEPS), true), SWEEP_DELAY);
    },
    dispose() {
      playing = false;
      sweeping = false;
      cancelAnimationFrame(frame);
      clearTimeout(timer);
      clearCut();
      plane.geometry.dispose();
      plane.material.dispose();
      scene.remove(group, cut);
      Object.assign(solid, { transparent: false, opacity: 1, depthWrite: true });
      solid.needsUpdate = true;
      panel.replaceChildren();
    },
  };
}
