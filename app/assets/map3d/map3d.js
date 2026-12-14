// Vesper's 3D map page: terrain from the app's elevation tiles, the chosen map draped on it, nodes as
// pins on poles as tall as their antennas (never less than ~30 px, the user's choice 2026-12-13:
// always visible; the label keeps the real height), you, and the line of sight as a ribbon in the air.
// Talks to the app through the "Vesper" channel (JSON) and window.vesper (calls from the app).
// Node names come from the mesh: only ever set as text (textContent), never as HTML.
// Nothing here logs: positions and tiles stay out of the console.
'use strict';
(function () {
  const post = (o) => {
    try { window.Vesper.postMessage(JSON.stringify(o)); } catch (_) { /* (no app: nothing to tell) */ }
  };

  // ---- Tiles from the app ----
  const pending = new Map();
  let nextId = 1;

  function bytes(b64) {
    const bin = atob(b64);
    const u = new Uint8Array(bin.length);
    for (let i = 0; i < bin.length; i++) u[i] = bin.charCodeAt(i);
    return u.buffer;
  }

  // The app's answer: the tile's bytes (base64), or '' when there's none
  window.vesperTile = function (id, b64) {
    const p = pending.get(id);
    if (!p) return;
    pending.delete(id);
    if (b64) p.resolve({ data: bytes(b64) }); else p.reject(new Error('no tile'));
  };

  maplibregl.addProtocol('vesper', (params, abort) => new Promise((resolve, reject) => {
    const m = /^vesper:\/\/([a-z_]+)\/(\d+)\/(\d+)\/(\d+)$/.exec(params.url);
    if (!m) { reject(new Error('bad tile')); return; }
    const id = nextId++;
    pending.set(id, { resolve, reject });
    abort.signal.addEventListener('abort', () => { if (pending.delete(id)) reject(new Error('aborted')); });
    post({ t: 'tile', id, s: m[1], z: +m[2], x: +m[3], y: +m[4] });
  }));

  // ---- The map ----
  let map = null;
  let ex = 1.5; // hills taller by
  let base = null; // the map style: {id, maxzoom}
  let nodes = [];
  let markers = [];
  let you = null;
  const empty = () => ({ type: 'FeatureCollection', features: [] });

  const baseSource = (b) => ({ type: 'raster', tiles: ['vesper://' + b.id + '/{z}/{x}/{y}'], tileSize: 256, maxzoom: b.maxzoom });
  const demSource = () => ({ type: 'raster-dem', tiles: ['vesper://terrarium/{z}/{x}/{y}'], tileSize: 256, maxzoom: 14, encoding: 'terrarium' });

  function style(b) {
    return {
      version: 8,
      sources: { base: baseSource(b), dem: demSource(), poles: { type: 'geojson', data: empty() }, los: { type: 'geojson', data: empty() } },
      layers: [
        { id: 'bg', type: 'background', paint: { 'background-color': '#1b1f24' } },
        { id: 'base', type: 'raster', source: 'base' },
        {
          id: 'poles', type: 'fill-extrusion', source: 'poles',
          paint: { 'fill-extrusion-color': ['get', 'c'], 'fill-extrusion-height': ['get', 'h'], 'fill-extrusion-base': 0, 'fill-extrusion-opacity': 0.95 },
        },
        {
          id: 'los', type: 'fill-extrusion', source: 'los',
          paint: { 'fill-extrusion-color': ['get', 'c'], 'fill-extrusion-height': ['get', 'h'], 'fill-extrusion-base': ['get', 'b'], 'fill-extrusion-opacity': 0.9 },
        },
      ],
      terrain: { source: 'dem', exaggeration: ex },
      sky: {
        'sky-color': '#7aa6d6', 'horizon-color': '#d6e4f0', 'fog-color': '#d6e4f0',
        'sky-horizon-blend': 0.6, 'horizon-fog-blend': 0.6, 'fog-ground-blend': 0.85, 'atmosphere-blend': 0,
      },
    };
  }

  // Hills shaded from the elevation, on every map: a draped map isn't lit, so at real height gentle
  // ground (a 40 m hill over a kilometre) looked flat (the user, 2026-12-13). Lighter on photos,
  // which have shadows of their own.
  function shade() {
    if (!map) return;
    if (map.getLayer('shade')) map.removeLayer('shade');
    if (!map.getSource('demhs')) map.addSource('demhs', demSource());
    const strength = base.id === 'usgs_imagery' ? 0.3 : 0.5;
    map.addLayer({ id: 'shade', type: 'hillshade', source: 'demhs', paint: { 'hillshade-exaggeration': strength } }, 'poles');
  }

  // A square [half] metres from the centre each way
  function square(lng, lat, half) {
    const dLat = half / 111320, dLng = half / (111320 * Math.cos(lat * Math.PI / 180));
    return [[[lng - dLng, lat - dLat], [lng + dLng, lat - dLat], [lng + dLng, lat + dLat], [lng - dLng, lat + dLat], [lng - dLng, lat - dLat]]];
  }

  // Metres per screen pixel at [lat] (MapLibre's world is 512 px at zoom 0)
  const mpp = (lat) => 40075016.686 * Math.cos(lat * Math.PI / 180) / (512 * Math.pow(2, map.getZoom()));
  // A pole: as tall as the antenna, stretched like the hills, but never under ~30 px
  const poleM = (d) => Math.max(d.ant * ex, 30 * mpp(d.lat));

  // Poles ~3 px wide (redrawn after zooming)
  function drawPoles() {
    const s = map && map.getSource('poles');
    if (!s) return;
    s.setData({
      type: 'FeatureCollection',
      features: nodes.map((d) => ({
        type: 'Feature',
        properties: { c: colour(d.c), h: poleM(d) },
        geometry: { type: 'Polygon', coordinates: square(d.lng, d.lat, Math.max(1.5, 1.5 * mpp(d.lat))) },
      })),
    });
    placePins();
  }

  // Each pin on its pole's top (a vertical height looks shorter the more the map is tilted)
  function placePins() {
    if (!map) return;
    const tilt = Math.sin(map.getPitch() * Math.PI / 180);
    markers.forEach((m, i) => {
      const d = nodes[i];
      if (d) m.setOffset([0, -(poleM(d) / mpp(d.lat)) * tilt]);
    });
    tidyLabels();
  }

  // Small drawn icons (no icon font in the page)
  const ICONS = {
    repeater: '<path d="M12 9.5 8 22M12 9.5 16 22M9.4 17.5h5.2"/><circle cx="12" cy="7.5" r="1.4" fill="#1b1f24"/>'
      + '<path d="M8.2 4.6a5 5 0 0 0 0 5.8M15.8 4.6a5 5 0 0 1 0 5.8"/>',
    room: '<path d="M4.5 5.5h15v10h-10l-5 4z"/>',
    person: '<circle cx="12" cy="8.5" r="3.4"/><path d="M5.5 20c0-3.8 3-5.8 6.5-5.8s6.5 2 6.5 5.8"/>',
    sensor: '<circle cx="12" cy="12" r="1.8" fill="#1b1f24"/><path d="M8.3 8.3a5.2 5.2 0 0 0 0 7.4M15.7 8.3a5.2 5.2 0 0 1 0 7.4"/>',
  };
  const svg = (k) => '<svg viewBox="0 0 24 24" fill="none" stroke="#1b1f24" stroke-width="2" stroke-linecap="round" '
    + 'stroke-linejoin="round">' + (ICONS[k] || ICONS.person) + '</svg>';
  const colour = (c) => (/^#[0-9a-fA-F]{6}$/.test(c) ? c : '#cccccc');

  function pin(d) {
    const el = document.createElement('div');
    el.className = 'node';
    const label = document.createElement('div');
    label.className = 'label';
    label.textContent = d.n;
    if (typeof d.top === 'number') {
      const h = document.createElement('span');
      h.className = 'h';
      h.textContent = ' · ' + Math.round(d.top) + ' m';
      label.appendChild(h);
    }
    const dot = document.createElement('div');
    dot.className = 'dot';
    dot.style.background = colour(d.c);
    dot.innerHTML = svg(d.kind); // (fixed drawings only, nothing from the mesh)
    el.append(label, dot);
    el.addEventListener('click', (e) => { e.stopPropagation(); post({ t: 'node', k: d.k }); });
    return quiet(new maplibregl.Marker({ element: el, anchor: 'bottom', opacityWhenCovered: '0.3' }).setLngLat([d.lng, d.lat])).addTo(map);
  }

  // Pins behind a hill are faded. MapLibre checks each pin for that up to 10 times a second while
  // the map moves, each check a read back from the graphics chip that makes it stop and wait: with
  // all the user's repeaters the 3D map crawled (2026-12-13; 80 pins: ~700 waits a second). Here
  // not while moving: once the map is still, a few pins a frame. (MapLibre's own check, called by
  // name: the bundled version is fixed.)
  const coverCheck = maplibregl.Marker.prototype._updateOpacity;
  function quiet(m) {
    m._updateOpacity = () => { /* (checked when still: checkCover) */ };
    return m;
  }
  let coverQueue = [], coverRunning = false;
  function checkCover() {
    if (!map || typeof coverCheck !== 'function') return;
    coverQueue = markers.concat(you ? [you] : []);
    if (coverRunning) return;
    coverRunning = true;
    const step = () => {
      if (!map || map.isMoving()) { coverQueue = []; coverRunning = false; return; }
      for (const m of coverQueue.splice(0, 6)) {
        try { coverCheck.call(m, true); } catch (_) { /* (a pin just removed) */ }
      }
      if (coverQueue.length) requestAnimationFrame(step); else coverRunning = false;
    };
    requestAnimationFrame(step);
  }

  // Labels that overlap: the nearer node's stays, the one behind hides (its pin stays; tap it for
  // its card). Nearer = lower on the screen, in a tilted view. Checked once per frame at most, from
  // where MapLibre puts each pin and its label's box measured once (labels don't change size):
  // measuring every label every frame made the page lay itself out again and again.
  const boxes = new WeakMap(); // marker -> its label's box from the pin's point
  const shown = new WeakMap(); // marker -> its label showing
  let tidyQueued = false;
  function tidyLabels() {
    if (tidyQueued || !map) return;
    tidyQueued = true;
    requestAnimationFrame(() => {
      tidyQueued = false;
      if (!map) return;
      for (const m of markers) { // (new pins: measured, all before anything's changed)
        if (boxes.has(m)) continue;
        const el = m.getElement(), label = el.firstChild;
        if (!label) continue;
        const e = el.getBoundingClientRect(), r = label.getBoundingClientRect();
        if (!e.width) continue; // (not laid out yet)
        const ax = e.left + e.width / 2, ay = e.bottom;
        boxes.set(m, { l: r.left - ax, t: r.top - ay, r: r.right - ax, b: r.bottom - ay });
      }
      const order = [];
      for (const m of markers) {
        const b = boxes.get(m);
        if (!b) continue;
        const p = map.project(m.getLngLat()), o = m.getOffset();
        const x = p.x + o.x, y = p.y + o.y;
        order.push({ m, y: p.y, l: x + b.l, t: y + b.t, r: x + b.r, b: y + b.b });
      }
      order.sort((a, b) => b.y - a.y);
      const kept = [];
      for (const k of order) {
        const hit = kept.some((q) => k.l < q.r && k.r > q.l && k.t < q.b && k.b > q.t);
        if (!hit) kept.push(k);
        if (shown.get(k.m) === !hit) continue;
        shown.set(k.m, !hit);
        k.m.getElement().firstChild.style.visibility = hit ? 'hidden' : 'visible';
      }
    });
  }

  // Long press (or a right click) on the map: that spot
  function longPress() {
    let timer = null, start = null, last = 0;
    const clear = () => { if (timer) { clearTimeout(timer); timer = null; } };
    const spot = (ll) => {
      const now = Date.now();
      if (now - last < 900) return; // (a long press can also send a right click)
      last = now;
      post({ t: 'spot', lat: ll.lat, lng: ll.lng });
    };
    map.on('touchstart', (e) => {
      clear();
      if (!e.originalEvent.touches || e.originalEvent.touches.length !== 1) return;
      start = e.point;
      const ll = e.lngLat;
      timer = setTimeout(() => { timer = null; spot(ll); }, 550);
    });
    map.on('touchmove', (e) => {
      if (start && (Math.abs(e.point.x - start.x) > 10 || Math.abs(e.point.y - start.y) > 10)) clear();
    });
    map.on('touchend', clear);
    map.on('touchcancel', clear);
    map.on('contextmenu', (e) => { clear(); spot(e.lngLat); });
  }

  function camera() {
    const c = map.getCenter();
    post({ t: 'cam', lat: c.lat, lng: c.lng, zoom: map.getZoom(), pitch: map.getPitch(), bearing: map.getBearing() });
  }

  const toRad = (d) => d * Math.PI / 180;
  function bearing(a, b) { // degrees from a to b ([lng, lat])
    const y = Math.sin(toRad(b[0] - a[0])) * Math.cos(toRad(b[1]));
    const x = Math.cos(toRad(a[1])) * Math.sin(toRad(b[1])) - Math.sin(toRad(a[1])) * Math.cos(toRad(b[1])) * Math.cos(toRad(b[0] - a[0]));
    return (Math.atan2(y, x) * 180 / Math.PI + 360) % 360;
  }

  // ---- Called by the app ----
  window.vesper = {
    // {style: {id, maxzoom}, lat, lng, zoom, pitch, bearing, ex}
    init(o) {
      ex = o.ex;
      base = o.style;
      try {
        map = new maplibregl.Map({
          container: 'map', style: style(base), center: [o.lng, o.lat], zoom: o.zoom, pitch: o.pitch, bearing: o.bearing || 0,
          maxPitch: 80, maxZoom: 18.5, attributionControl: false, pitchWithRotate: true,
          // (phones' screens are ~3 pixels to the point: drawn at 2 there, half the work, hardly seen)
          pixelRatio: Math.min(window.devicePixelRatio || 1, 2),
        });
      } catch (e) {
        post({ t: 'fail', why: String((e && e.message) || e) });
        return;
      }
      map.on('error', () => { /* (a missing tile: left blank) */ });
      // Ready once the style is set up: not waiting for tiles (on a weak signal they can take a
      // while, and the app gives the page 20 s to answer)
      let started = false;
      const start = () => {
        if (started) return;
        started = true;
        shade();
        drawPoles();
        post({ t: 'ready' });
      };
      map.once('style.load', start);
      map.once('load', start);
      if (map.isStyleLoaded()) start();
      map.on('moveend', camera);
      map.on('zoomend', drawPoles);
      map.on('pitchend', placePins);
      // Pins made before the detailed heights came in stay where they were put (MapLibre moves
      // them only with the camera): put them back on the ground as heights arrive, and when idle
      let again = null;
      const replace = () => {
        if (again) return;
        again = setTimeout(() => {
          again = null;
          for (const m of markers) m.setLngLat(m.getLngLat());
          if (you) you.setLngLat(you.getLngLat());
          tidyLabels();
          checkCover();
        }, 150);
      };
      map.on('sourcedata', (e) => { if (e.sourceId === 'dem' && e.tile) replace(); });
      map.on('idle', replace);
      map.on('move', tidyLabels);
      map.getCanvas().addEventListener('webglcontextlost', () => post({ t: 'fail', why: 'The 3D view stopped (graphics)' }));
      longPress();
    },

    // [{k, n, kind, c, lat, lng, ant, top}]
    setNodes(list) {
      for (const m of markers) m.remove();
      nodes = Array.isArray(list) ? list.filter((d) => typeof d.ant === 'number' && d.ant >= 0) : [];
      markers = nodes.map(pin);
      drawPoles();
    },

    setYou(p) { // {lat, lng} or null
      if (!p) { if (you) { you.remove(); you = null; } return; }
      if (!you) {
        const el = document.createElement('div');
        el.className = 'you';
        you = quiet(new maplibregl.Marker({ element: el, opacityWhenCovered: '0.4' }).setLngLat([p.lng, p.lat])).addTo(map);
      } else {
        you.setLngLat([p.lng, p.lat]);
      }
    },

    setExaggeration(v) {
      ex = v;
      map.setTerrain({ source: 'dem', exaggeration: v });
      drawPoles();
    },

    setStyle(b) {
      base = b;
      map.removeLayer('base');
      map.removeSource('base');
      map.addSource('base', baseSource(b));
      map.addLayer({ id: 'base', type: 'raster', source: 'base' }, 'poles');
      shade();
    },

    // The line of sight: ribbon segments (GeoJSON from the app) between a and b ([lng, lat]).
    // [fit]: the camera looks at it from the side, you on the left (like the profile).
    showLos(geo, a, b, fit) {
      map.getSource('los').setData(geo);
      if (!fit) return;
      const br = bearing(a, b);
      const bounds = new maplibregl.LngLatBounds(a, a).extend(b);
      const cam = map.cameraForBounds(bounds, { padding: 70, bearing: br - 90 });
      if (cam) map.flyTo({ center: cam.center, zoom: cam.zoom - 0.4, bearing: br - 90, pitch: 62, duration: 1200 });
    },

    clearLos() { map.getSource('los').setData(empty()); },

    flyTo(p) { map.flyTo({ center: [p.lng, p.lat], zoom: Math.max(map.getZoom(), p.zoom || 0), duration: 800 }); },

    north() { map.easeTo({ bearing: 0, duration: 500 }); },
  };

  post({ t: 'page' });
})();
