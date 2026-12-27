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

  // Dark mode (the phone's): drawn maps' brightness turned over with the hues turned back (white
  // paper dark grey, water still blue), photos dimmed; a night sky. Same as the flat map's.
  // (The haze on the ground is MapLibre's, patched: see tools/patch_maplibre_fog.py. Unpatched,
  // the ground at your feet at eye level went pure blue and black.)
  const rasterPaint = (b) => (!b.dark ? {}
    : b.id === 'usgs_imagery' ? { 'raster-brightness-max': 0.7 }
      : { 'raster-brightness-min': 0.9, 'raster-brightness-max': 0.1, 'raster-hue-rotate': 180 });
  const sky = (b) => (b.dark
    ? {
      'sky-color': '#0b1424', 'horizon-color': '#24324a', 'fog-color': '#24324a',
      'sky-horizon-blend': 0.6, 'horizon-fog-blend': 0.6, 'fog-ground-blend': 0.85, 'atmosphere-blend': 0,
    }
    : {
      'sky-color': '#7aa6d6', 'horizon-color': '#d6e4f0', 'fog-color': '#d6e4f0',
      'sky-horizon-blend': 0.6, 'horizon-fog-blend': 0.6, 'fog-ground-blend': 0.85, 'atmosphere-blend': 0,
    });

  function style(b) {
    return {
      version: 8,
      sources: { base: baseSource(b), dem: demSource(), poles: { type: 'geojson', data: empty() }, los: { type: 'geojson', data: empty() } },
      layers: [
        { id: 'bg', type: 'background', paint: { 'background-color': '#1b1f24' } },
        { id: 'base', type: 'raster', source: 'base', paint: rasterPaint(b) },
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
      sky: sky(b),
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
  // (at eye level: real size; the scale there is the map centre's, far ahead)
  const poleM = (d) => (eye ? d.ant * ex : Math.max(d.ant * ex, 30 * mpp(d.lat)));

  // Poles ~3 px wide (redrawn after zooming)
  function drawPoles() {
    const s = map && map.getSource('poles');
    if (!s) return;
    s.setData({
      type: 'FeatureCollection',
      features: nodes.map((d) => ({
        type: 'Feature',
        properties: { c: colour(d.c), h: poleM(d) },
        geometry: { type: 'Polygon', coordinates: square(d.lng, d.lat, eye ? 1 : Math.max(1.5, 1.5 * mpp(d.lat))) },
      })),
    });
    placePins();
  }

  // Each pin on its pole's top. From above: the pole's height in screen pixels at the map's scale,
  // after a zoom or tilt (cheap, and close enough there). At eye level the scale differs with
  // distance, so the top is projected as MapLibre draws the pole (its ground plus the pole), every
  // move (with 80 pins that every move halved the frame rate from above: eye level only). Pins
  // behind you are hidden there (a point behind the camera lands mirrored on screen).
  function placePins() {
    if (!map) return;
    if (eye) { placeExact(); return; }
    const tilt = Math.sin(map.getPitch() * Math.PI / 180);
    markers.forEach((m, i) => {
      const d = nodes[i];
      if (!d) return;
      park(m, false);
      m.setOffset([0, -(poleM(d) / mpp(d.lat)) * tilt]);
    });
    if (you) you.getElement().style.display = '';
    tidyLabels();
  }

  function placeExact() {
    const tr = map.transform, ter = map.terrain;
    const cam = eye ? tr.getCameraLngLat() : null;
    // (half the view's width in degrees, and some: pins further round are off the screen)
    const cv = map.getCanvas();
    const side = Math.atan(Math.tan(toRad(map.getVerticalFieldOfView() / 2)) * cv.clientWidth / Math.max(1, cv.clientHeight)) * 180 / Math.PI + 8;
    markers.forEach((m, i) => {
      const d = nodes[i];
      if (!d) return;
      const ll = m.getLngLat();
      const el = m.getElement();
      const behind = cam !== null && (ll.distanceTo(cam) < 3 || turnFrom(bearing([cam.lng, cam.lat], [ll.lng, ll.lat])) > side);
      park(m, behind);
      if (behind) return;
      let off = null;
      try {
        const base = map.project(ll);
        const g = ter ? ter.getElevationForLngLat(ll, tr) : 0;
        const top = tr.coordinatePoint(maplibregl.MercatorCoordinate.fromLngLat(ll), g + poleM(d), tr._pixelMatrix3D);
        if (isFinite(top.x) && isFinite(top.y)) off = [top.x - base.x, top.y - base.y];
      } catch (_) { /* (below: the simple way) */ }
      if (!off) off = [0, -(poleM(d) / mpp(d.lat)) * Math.sin(map.getPitch() * Math.PI / 180)];
      const was = m.getOffset();
      if (Math.abs(was.x - off[0]) > 0.3 || Math.abs(was.y - off[1]) > 0.3) m.setOffset(off); // (which moves it again)
    });
    if (you) {
      const ll = you.getLngLat();
      const hide = cam !== null && (ll.distanceTo(cam) < 15 || turnFrom(bearing([cam.lng, cam.lat], [ll.lng, ll.lat])) > side);
      you.getElement().style.display = hide ? 'none' : '';
    }
    tidyNow();
  }
  // A pin out of view: hidden, and MapLibre stops placing it every frame (each pin's own
  // 'move' handler; at eye level most are round the side or behind) until it's back in view
  const parked = new WeakSet();
  function park(m, out) {
    if (out === parked.has(m)) return;
    const el = m.getElement();
    if (out) {
      parked.add(m);
      el.style.display = 'none';
      if (typeof m._update === 'function') map.off('move', m._update);
    } else {
      parked.delete(m);
      el.style.display = '';
      if (typeof m._update === 'function') { map.on('move', m._update); m._update(); }
    }
  }

  // How far [b] (degrees) is from the way the camera faces, 0 to 180
  const turnFrom = (b) => { const t = Math.abs(((b - map.getBearing()) % 360 + 540) % 360 - 180); return t; };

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
      h.textContent = ' · ' + (d.topText || Math.round(d.top) + ' m');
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
      tidyNow();
    });
  }
  function tidyNow() {
    if (!map) return;
    {
      for (const m of markers) { // (new pins: measured, all before anything's changed)
        if (boxes.has(m) || m.getElement().style.display === 'none') continue;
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
        if (!b || m.getElement().style.display === 'none') continue;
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
    }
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
    if (eye) return; // (at eye level the app keeps the camera from before)
    const c = map.getCenter();
    post({ t: 'cam', lat: c.lat, lng: c.lng, zoom: map.getZoom(), pitch: map.getPitch(), bearing: map.getBearing() });
  }

  // MapLibre 5.24.1 finds the ground under a point (every pin's place, every frame) by first
  // working out every map piece in view, to pick the detail level: with 291 pins, 291 times a
  // frame, the 3D map's main lag. That level is the same for the whole frame: worked out once
  // per camera position (the camera's matrix is new for each), then the plain lookup.
  function fastGround() {
    const ter = map.terrain;
    if (!ter) return;
    const T = Object.getPrototypeOf(ter);
    if (T.vesperFast || typeof T.getElevationForLngLat !== 'function' || typeof T.getElevationForLngLatZoom !== 'function') return;
    const slow = T.getElevationForLngLat;
    T.vesperFast = true;
    T.getElevationForLngLat = function (ll, tr) {
      const key = tr && tr._pixelMatrix3D;
      if (key && this.vesperKey === key && this.vesperTr === tr) return this.getElevationForLngLatZoom(ll, this.vesperZ);
      let z = null;
      const own = T.getElevationForLngLatZoom;
      this.getElevationForLngLatZoom = (l, zz) => { z = zz; return own.call(this, l, zz); };
      try {
        return slow.call(this, ll, tr);
      } finally {
        delete this.getElevationForLngLatZoom;
        if (key && z !== null) { this.vesperKey = key; this.vesperTr = tr; this.vesperZ = z; }
      }
    };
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
          // (not drawn at fewer pixels than the screen's: MapLibre's hill check, checkCover, then
          // reads the wrong spot; 5.24.1, depthAtPoint)
        });
      } catch (e) {
        post({ t: 'fail', why: String((e && e.message) || e) });
        return;
      }
      map.on('error', () => { /* (a missing tile: left blank) */ });
      map.on('terrain', fastGround);
      // Ready once the style is set up: not waiting for tiles (on a weak signal they can take a
      // while, and the app gives the page 20 s to answer)
      let started = false;
      const start = () => {
        if (started) return;
        started = true;
        fastGround();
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
      map.on('move', () => { if (eye) placeExact(); else tidyLabels(); });
      // Pins made before the detailed heights came in stay where they were put (MapLibre moves
      // them only with the camera): put them back on the ground as heights arrive, and when idle
      let again = null;
      const replace = () => {
        if (again) return;
        again = setTimeout(() => {
          again = null;
          for (const m of markers) m.setLngLat(m.getLngLat());
          if (you) you.setLngLat(you.getLngLat());
          if (eye) eyeSettle();
          placePins();
          checkCover();
        }, 150);
      };
      map.on('sourcedata', (e) => { if (e.sourceId === 'dem' && e.tile) replace(); });
      map.on('idle', replace);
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
      // (the ground's own height changed in place: MapLibre 5.24.1's setTerrain builds new ground
      // without freeing the old one's graphics memory, ~60 MB a time in a small test window, more
      // on a phone's screen; with the hills slider and eye level it ran out and pieces of ground
      // near you were drawn blue or black, 2026-12-14. The height is read fresh each frame.)
      const t = map.terrain;
      if (t && typeof t.exaggeration === 'number') {
        t.exaggeration = v;
        t.options = Object.assign({}, t.options, { exaggeration: v });
        const tr = map.transform;
        try {
          tr.setMinElevationForCurrentTile(t.getMinTileElevationForLngLatZoom(tr.center, tr.tileZoom));
          if (!eye) tr.setElevation(t.getElevationForLngLatZoom(tr.center, tr.tileZoom));
        } catch (_) { /* (no ground loaded there yet: on the next move) */ }
        for (const m of markers) m.setLngLat(m.getLngLat()); // (on the new ground)
        if (you) you.setLngLat(you.getLngLat());
        map.triggerRepaint();
      } else {
        map.setTerrain({ source: 'dem', exaggeration: v });
      }
      fastGround();
      drawPoles();
      if (eye) eyeSettle();
    },

    // (the same map darkened or not: only recoloured, the tiles kept)
    setStyle(b) {
      if (!map) return;
      const same = base && base.id === b.id && base.maxzoom === b.maxzoom;
      base = b;
      if (same) {
        for (const k of ['raster-brightness-min', 'raster-brightness-max', 'raster-hue-rotate']) {
          map.setPaintProperty('base', k + '-transition', { duration: 0, delay: 0 }); // (at once, not faded in)
          map.setPaintProperty('base', k, undefined);
        }
        for (const [k, v] of Object.entries(rasterPaint(b))) map.setPaintProperty('base', k, v);
        // (with terrain each ground piece is drawn once into an image and kept until its tiles
        // change, not its colours (5.24.1): those images dropped, so they're drawn again; and
        // again once it's settled, in case one was drawn before the new colours applied)
        const redraw = () => {
          const tm = map && map.terrain && map.terrain.tileManager;
          if (tm && typeof tm.freeRtt === 'function') tm.freeRtt();
          if (map) map.triggerRepaint();
        };
        redraw();
        requestAnimationFrame(redraw);
        map.once('idle', redraw);
      } else {
        map.removeLayer('base');
        map.removeSource('base');
        map.addSource('base', baseSource(b));
        map.addLayer({ id: 'base', type: 'raster', source: 'base', paint: rasterPaint(b) }, map.getLayer('shade') ? 'shade' : 'poles');
        shade();
      }
      map.setSky(sky(b));
    },

    // The line of sight: ribbon segments (GeoJSON from the app) between a and b ([lng, lat]).
    // [fit]: the camera looks at it from the side, you on the left (like the profile).
    showLos(geo, a, b, fit) {
      map.getSource('los').setData(geo);
      if (!fit || eye) return; // (at eye level the view stays where you stand)
      const br = bearing(a, b);
      const bounds = new maplibregl.LngLatBounds(a, a).extend(b);
      const cam = map.cameraForBounds(bounds, { padding: 70, bearing: br - 90 });
      if (cam) map.flyTo({ center: cam.center, zoom: cam.zoom - 0.4, bearing: br - 90, pitch: 62, duration: 1200 });
    },

    clearLos() { map.getSource('los').setData(empty()); },

    flyTo(p) { map.flyTo({ center: [p.lng, p.lat], zoom: Math.max(map.getZoom(), p.zoom || 0), duration: 800 }); },

    north() { map.easeTo({ bearing: 0, duration: 500 }); },

    // Eye level at {lat, lng}: head height [h] m over the ground ([ground]: the app's height there,
    // until the page's own is in), facing [bearing]
    eye(o) { eyeOn(o); },
    eyeOff() { eyeLeave(); },
    // The compass at eye level: {s: the app's count of times it was turned on, b: bearing from true
    // north, p: pitch (90 level)}, or null (off)
    face(o) { faceTo(o); },
  };

  // ---- Eye level (the user's choice 2026-12-14: to judge how steep the ground really is) ----
  // The camera stands at a spot, head height over the ground as drawn, the hills at their real
  // height (the app sets 1x), and looks out level, with a field of view near a phone camera's.
  // MapLibre's gestures turn the map about the point looked at, far ahead at eye level: here a drag
  // turns the view about you instead, and a pinch narrows or widens it; you stay put.
  let eye = null; // {ll, h, ground, saved}
  // (up to 30 degrees over level: a hilltop above you, the phone tilted up at it)
  const EYE_FOV = 60, EYE_PITCH_MIN = 55, EYE_PITCH_MAX = 120;
  const HANDLERS = ['dragPan', 'dragRotate', 'scrollZoom', 'boxZoom', 'doubleClickZoom', 'touchZoomRotate', 'touchPitch', 'keyboard'];

  // The camera's height: the ground as drawn there, plus head height. Where no ground's loaded
  // yet MapLibre says 0 m (sea level: 250 m under these hills, on the phone), and a coarse
  // piece can be off by tens of metres: the app's own height there (from the same elevation)
  // is used unless the drawn ground agrees with it, and kept as a floor; re-checked as pieces
  // load.
  function eyeAlt() {
    let g = null;
    try { g = map.queryTerrainElevation(eye.ll); } catch (_) { /* (not drawn there yet) */ }
    const own = typeof eye.ground === 'number' && isFinite(eye.ground) ? eye.ground * ex : null;
    if (typeof g !== 'number' || !isFinite(g)) g = own !== null ? own : 0;
    else if (own !== null && Math.abs(g - own) > 30) g = Math.max(g, own);
    return g + eye.h;
  }

  function eyeLook(br, pitch) {
    if (!eye || !map) return;
    const p = Math.max(EYE_PITCH_MIN, Math.min(EYE_PITCH_MAX, pitch));
    // (roll 0 given: left out, the answer's roll is undefined and the jump breaks MapLibre's matrices)
    map.jumpTo(map.calculateCameraOptionsFromCameraLngLatAltRotation(eye.ll, eyeAlt(), br, p, 0));
    nearClip();
  }

  // MapLibre (5.24.1) draws nothing nearer the camera than a fiftieth of the screen's height in
  // map pixels at the point looked at: ~10 km ahead at eye level, that's tens to hundreds of
  // metres, and the ground at your feet went missing (the next piece's hanging edge showing as
  // streaks, on the phone). Its far limit there is ~6 km, cutting off hills on the skyline. At
  // eye level: from half a metre to EYE_FAR_M.
  const EYE_FAR_M = 50000;
  function nearClip() {
    const tr = map.transform;
    if (typeof tr.overrideNearFarZ !== 'function') return;
    tr.clearNearFarZOverride(); // (MapLibre's own limits, for this view)
    const ppm = tr.worldSize * maplibregl.MercatorCoordinate.fromLngLat(tr.center).meterInMercatorCoordinateUnits();
    if (!isFinite(ppm) || ppm <= 0) return;
    tr.overrideNearFarZ(Math.min(tr.nearZ, 0.5 * ppm), Math.max(isFinite(tr.farZ) ? tr.farZ : 0, (window.FARM || EYE_FAR_M) * ppm));
  }

  // Again on the ground as drawn (finer heights come in after the jump): only when it's moved
  function eyeSettle() {
    if (!eye || !map) return;
    if (Math.abs(map.transform.getCameraAltitude() - eyeAlt()) < 0.3 && map.transform.getCameraLngLat().distanceTo(eye.ll) < 1) return;
    eyeLook(map.getBearing(), map.getPitch());
  }

  let eyeTouch = null;
  function eyeDown(e) {
    const t = e.touches;
    if (t && t.length === 2) {
      eyeTouch = { pinch: Math.hypot(t[0].clientX - t[1].clientX, t[0].clientY - t[1].clientY), fov: map.getVerticalFieldOfView() };
    } else {
      const p = t ? t[0] : e;
      eyeTouch = { x: p.clientX, y: p.clientY, sx: p.clientX, sy: p.clientY };
    }
  }
  function eyeMove(e) {
    if (!eyeTouch || !eye) return;
    const t = e.touches;
    if (e.cancelable) e.preventDefault();
    if (t && t.length === 2 && eyeTouch.pinch) {
      const d = Math.hypot(t[0].clientX - t[1].clientX, t[0].clientY - t[1].clientY);
      if (d < 10) return;
      map.setVerticalFieldOfView(Math.max(15, Math.min(80, eyeTouch.fov * eyeTouch.pinch / d)));
      eyeLook(map.getBearing(), map.getPitch());
      return;
    }
    if (eyeTouch.pinch) return; // (a pinch ending: one finger left)
    const p = t ? t[0] : e;
    if (!t && !(e.buttons & 1)) return;
    // (a drag with the compass on pauses it: looking round by hand; the app's button turns it back on)
    if (face) {
      if (Math.hypot(p.clientX - eyeTouch.sx, p.clientY - eyeTouch.sy) < 8) return;
      if (isFinite(face.s)) faceHand = Math.max(faceHand, face.s);
      faceTo(null);
      post({ t: 'hand' });
    }
    // (the scene follows the finger: as many degrees as the view shows per pixel)
    const k = map.getVerticalFieldOfView() / map.getCanvas().clientHeight;
    const dx = p.clientX - eyeTouch.x, dy = p.clientY - eyeTouch.y;
    eyeTouch.x = p.clientX;
    eyeTouch.y = p.clientY;
    eyeLook(map.getBearing() - dx * k, map.getPitch() + dy * k);
  }
  function eyeUp(e) {
    if (e.touches && e.touches.length === 1) { eyeDown(e); return; } // (from a pinch to a drag)
    eyeTouch = null;
  }
  const EYE_EVENTS = [['touchstart', eyeDown], ['touchmove', eyeMove], ['touchend', eyeUp], ['touchcancel', eyeUp],
    ['mousedown', eyeDown], ['mousemove', eyeMove], ['mouseup', eyeUp]];

  function eyeOn(o) {
    if (!map || typeof o !== 'object' || !isFinite(o.lat) || !isFinite(o.lng)) return;
    const ll = new maplibregl.LngLat(o.lng, o.lat);
    const h = isFinite(o.h) ? Math.max(0.5, Math.min(200, o.h)) : 1.7;
    const first = !eye;
    if (!eye) {
      eye = {
        saved: { center: map.getCenter(), zoom: map.getZoom(), pitch: map.getPitch(), bearing: map.getBearing(), fov: map.getVerticalFieldOfView() },
      };
      for (const n of HANDLERS) map[n].disable();
      const box = map.getCanvasContainer();
      box.style.touchAction = 'none';
      for (const [ev, f] of EYE_EVENTS) box.addEventListener(ev, f, { passive: false });
      map.setMaxZoom(24);
      map.setMaxPitch(EYE_PITCH_MAX);
      map.setVerticalFieldOfView(EYE_FOV);
      // (MapLibre otherwise keeps putting the point looked at, ~10 km ahead here, on the ground
      // there, and the camera goes up or down with it: 300 m up in a test)
      map.setCenterClampedToGround(false);
    }
    eye.ll = ll;
    eye.h = h;
    eye.ground = o.ground;
    // (looking level at first; moving on, as you walk, the way you're looking is kept)
    eyeLook(isFinite(o.bearing) ? o.bearing : map.getBearing(), first ? 88 : map.getPitch());
    if (first) drawPoles(); else placePins();
    // (and twice a second while there: as ground loads under you the height follows it)
    if (!eye.timer) eye.timer = setInterval(eyeSettle, 500);
  }

  // The compass (the user's choices 2026-12-17: on by itself at eye level where you are; turning and
  // tilting the phone turn and tilt the view; a drag pauses it). The phone's readings come ~30 times a
  // second, a little jittery: the view eases to the newest (most of the way in a tenth of a second),
  // the short way round, and stops once there. Each time the app turns the compass on it numbers the
  // readings anew [s]: after a drag, readings already on their way (that number or older) are let go.
  let face = null, faceAt = null, faceRaf = 0, faceT = 0, faceHand = 0;
  function faceTo(o) {
    if (!o || !eye || !map || !isFinite(o.b) || !isFinite(o.p)) {
      face = null;
      if (faceRaf) cancelAnimationFrame(faceRaf);
      faceRaf = 0;
      return;
    }
    if (isFinite(o.s) && o.s <= faceHand) return; // (paused by a drag)
    face = { s: o.s, b: ((o.b % 360) + 360) % 360, p: Math.max(EYE_PITCH_MIN, Math.min(EYE_PITCH_MAX, o.p)) };
    if (!faceRaf) {
      faceAt = { b: map.getBearing(), p: map.getPitch() };
      // (held still, the readings wobble a few tenths of a degree: not redrawn for that, which
      // would keep the 3D view drawing all the time)
      const db = ((face.b - faceAt.b) % 360 + 540) % 360 - 180;
      if (Math.abs(db) < 0.4 && Math.abs(face.p - faceAt.p) < 0.4) return;
      faceT = performance.now();
      faceRaf = requestAnimationFrame(faceStep);
    }
  }
  function faceStep(now) {
    faceRaf = 0;
    if (!face || !eye || !map) return;
    const db = ((face.b - faceAt.b) % 360 + 540) % 360 - 180, dp = face.p - faceAt.p;
    if (Math.abs(db) < 0.05 && Math.abs(dp) < 0.05) return; // (there: the next reading starts it again)
    const k = 1 - Math.exp(-Math.max(0, Math.min(200, now - faceT)) / 45);
    faceT = now;
    faceAt = { b: faceAt.b + db * k, p: faceAt.p + dp * k };
    eyeLook(faceAt.b, faceAt.p);
    faceRaf = requestAnimationFrame(faceStep);
  }

  function eyeLeave() {
    if (!eye || !map) return;
    const s = eye.saved;
    faceTo(null);
    clearInterval(eye.timer);
    eye = null;
    eyeTouch = null;
    const box = map.getCanvasContainer();
    for (const [ev, f] of EYE_EVENTS) box.removeEventListener(ev, f);
    box.style.touchAction = '';
    for (const n of HANDLERS) map[n].enable();
    map.setCenterClampedToGround(true);
    if (typeof map.transform.clearNearFarZOverride === 'function') map.transform.clearNearFarZOverride();
    map.setVerticalFieldOfView(s.fov);
    map.jumpTo({ center: s.center, zoom: s.zoom, pitch: s.pitch, bearing: s.bearing });
    map.setMaxPitch(80);
    map.setMaxZoom(18.5);
    drawPoles();
  }

  post({ t: 'page' });
})();
