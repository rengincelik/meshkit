// Sorun katmanları ve lejant. Listeler core'dan gelir (viewer/src/problems.cpp).
import * as THREE from 'three';
import { LineSegments2 } from 'three/addons/lines/LineSegments2.js';
import { LineSegmentsGeometry } from 'three/addons/lines/LineSegmentsGeometry.js';
import { LineMaterial } from 'three/addons/lines/LineMaterial.js';

const CATEGORIES = [
  { key: 'boundaryEdges', label: 'Boundary edges', color: '#ff5252', size: 2,
    note: 'Used by one face only: the surface is open here.' },
  { key: 'nonManifoldEdges', label: 'Non-manifold edges', color: '#e040fb', size: 2,
    note: 'Shared by three or more faces.' },
  { key: 'windingEdges', label: 'Inconsistent winding', color: '#ffab00', size: 2,
    note: 'Two faces run along the edge in the same direction, so one is flipped.' },
  { key: 'degenerateFaces', label: 'Degenerate triangles', color: '#00e5ff', size: 3,
    note: 'Zero or almost zero area, or collapsed by welding. Outlined.' },
];
const PALETTE = ['#5c9ded', '#66bb6a', '#ffca28', '#ab47bc', '#ef5350', '#26c6da', '#ff8a65', '#9ccc65'];
const COMPONENT_LIST = 10;

export function createProblemView(problems, { position, triangles, panel, render, focusFaces, format }) {
  const group = new THREE.Group();
  const gather = (indices) => {
    const out = new Float32Array(indices.length * 3);
    indices.forEach((v, i) => out.set(position.subarray(v * 3, v * 3 + 3), i * 3));
    return out;
  };
  const el = (tag, text) => {
    const node = document.createElement(tag);
    if (text !== undefined) node.textContent = text;
    return node;
  };

  function outline(indices, color, width) {
    const geometry = new LineSegmentsGeometry().setPositions(gather(indices));
    const lines = new LineSegments2(geometry,
      new LineMaterial({ color, linewidth: width, depthTest: false }));
    lines.renderOrder = 1;   // arkada kalan sorun da görünür
    lines.frustumCulled = false;
    return lines;
  }

  function fill(indices, color) {
    const geometry = new THREE.BufferGeometry()
      .setAttribute('position', new THREE.BufferAttribute(gather(indices), 3));
    return new THREE.Mesh(geometry, new THREE.MeshBasicMaterial({
      color, side: THREE.DoubleSide, transparent: true, opacity: 0.35, depthWrite: false,
      polygonOffset: true, polygonOffsetFactor: -1, polygonOffsetUnits: -2,
    }));
  }

  // Çökmüş üçgenin alanı yoktur: üç kenarı ve köşeleri çizilir.
  function degenerate(indices, color, width) {
    const sides = new Uint32Array(indices.length * 2);
    for (let i = 0; i < indices.length; i += 3) {
      const [a, b, c] = indices.subarray(i, i + 3);
      sides.set([a, b, b, c, c, a], i * 2);
    }
    const g = new THREE.Group();
    const dots = new THREE.Points(
      new THREE.BufferGeometry().setAttribute('position', new THREE.BufferAttribute(gather(indices), 3)),
      new THREE.PointsMaterial({ color, size: 8, sizeAttenuation: false, depthTest: false }));
    dots.renderOrder = 1;
    g.add(outline(sides, color, width), dots);
    return g;
  }

  const rows = [];
  for (const c of CATEGORIES) {
    const indices = problems[c.key];
    const count = indices.length / (c.key === 'degenerateFaces' ? 3 : 2);
    let layer = null;
    if (count) {
      layer = c.key === 'degenerateFaces' ? degenerate(indices, c.color, c.size) : outline(indices, c.color, c.size);
      if (c.key === 'windingEdges') layer = new THREE.Group().add(fill(problems.windingFaces, c.color), layer);
      group.add(layer);
    }
    rows.push(toggle(c.label, c.color, count, count > 0, (on) => { layer.visible = on; }, c.note));
  }

  // Parça renkleri: istenince kurulur (büyük mesh'te bellek tutar).
  const { ofFace, count } = problems.components;
  let colored = null;
  function colorComponents() {
    const corners = new Uint32Array(triangles);
    const geometry = new THREE.BufferGeometry()
      .setAttribute('position', new THREE.BufferAttribute(gather(corners), 3));
    const colors = new Float32Array(corners.length * 3);
    const palette = PALETTE.map((hex) => new THREE.Color(hex));
    const none = new THREE.Color('#777777');   // çökmüş yüz hiçbir parçada değil
    for (let f = 0; f < ofFace.length; f++) {
      const c = ofFace[f] === 0xffffffff ? none : palette[ofFace[f] % palette.length];
      for (let k = 0; k < 3; k++) colors.set([c.r, c.g, c.b], (f * 3 + k) * 3);
    }
    geometry.setAttribute('color', new THREE.BufferAttribute(colors, 3));
    const mesh = new THREE.Mesh(geometry, new THREE.MeshStandardMaterial({
      vertexColors: true, flatShading: true, side: THREE.DoubleSide,
      polygonOffset: true, polygonOffsetFactor: 0.5, polygonOffsetUnits: 0.5,   // solid'in önünde, wireframe'in arkasında
    }));
    group.add(mesh);
    return mesh;
  }

  const componentList = el('ul');
  componentList.hidden = true;
  rows.push(toggle('Colour components', null, count, false, (on) => {
    if (on && !colored) {
      colored = colorComponents();
      listComponents();
    }
    if (colored) colored.visible = on;
    componentList.hidden = !on;
  }, 'Faces connected through shared edges. Touching at a corner is not enough.'));

  function listComponents() {
    const sizes = new Array(count).fill(0);
    for (const c of ofFace) if (c !== 0xffffffff) sizes[c] += 1;
    const order = sizes.map((size, id) => ({ size, id })).sort((a, b) => b.size - a.size);
    for (const { size, id } of order.slice(0, COMPONENT_LIST)) {
      const button = el('button', `Component ${id}: ${format(size)} ${size === 1 ? 'face' : 'faces'}`);
      button.type = 'button';
      button.className = 'link';
      button.style.color = PALETTE[id % PALETTE.length];
      button.addEventListener('click', () => {
        const indices = [];
        ofFace.forEach((c, f) => { if (c === id) indices.push(f); });
        focusFaces(indices);
      });
      const item = el('li');
      item.append(button);
      componentList.append(item);
    }
    if (count > COMPONENT_LIST) componentList.append(el('li', `… ${count - COMPONENT_LIST} more`));
  }

  function toggle(label, color, n, checked, onChange, note) {
    const row = el('label');
    row.className = 'legend';
    row.title = note;
    const input = el('input');
    Object.assign(input, { type: 'checkbox', checked, disabled: n === 0 });
    input.addEventListener('change', () => { onChange(input.checked); render(); });
    const swatch = el('span');
    swatch.className = 'swatch';
    if (color) swatch.style.background = color;
    else swatch.style.background = `linear-gradient(90deg, ${PALETTE.slice(0, 3).join(', ')})`;
    const text = el('span', label);
    const small = el('small', note);
    text.append(el('br'), small);
    row.append(input, swatch, text, el('span', format(n)));
    return row;
  }

  panel.replaceChildren(el('h2', 'Topology and validation'), ...rows, componentList);

  return {
    group,
    dispose() {
      group.traverse((o) => { o.geometry?.dispose(); o.material?.dispose(); });
      group.removeFromParent();
      panel.replaceChildren();
    },
  };
}
