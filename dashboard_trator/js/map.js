// =====================================================================
// map.js — tudo do Leaflet (mapa, marcador, rastro, camadas).
// API pública: init, moveTo, setStale, toggleSatellite, center, addEngate
// =====================================================================
window.MapView = (() => {
  const cfg = CONFIG.map;
  let map, marker, trail, engateLayer;
  let streetIdx = 0, streetLayer, satLayer;
  let isSatellite = false, follow = true;
  let lastLatLng = null;
  let hasFirstFix = false;
  let animFrame = null;
  const trailPts = [];

  function makeLayer(def) {
    const layer = L.tileLayer(def.url, {
      subdomains: def.subdomains || "abc",
      maxZoom: 21,
      maxNativeZoom: def.maxNativeZoom || 19,   // acima disso o Leaflet amplia o tile (sem cinza)
      attribution: def.attribution
    });
    layer._stats = { ok: 0, err: 0 };
    layer.on("tileload", () => { layer._stats.ok++; });
    layer.on("tileerror", () => {
      layer._stats.err++;
      // Provedor de ruas bloqueado/fora do ar: passa para o próximo da lista
      if (layer === streetLayer && !isSatellite &&
          layer._stats.ok === 0 && layer._stats.err >= 4) nextStreetProvider();
    });
    return layer;
  }

  function nextStreetProvider() {
    if (streetIdx + 1 >= cfg.streetLayers.length) return;
    console.warn(`Mapa: "${cfg.streetLayers[streetIdx].name}" falhou, trocando para "${cfg.streetLayers[streetIdx + 1].name}"`);
    map.removeLayer(streetLayer);
    streetIdx++;
    streetLayer = makeLayer(cfg.streetLayers[streetIdx]);
    streetLayer.addTo(map);
  }

  function tractorIcon() {
    return L.divIcon({
      className: "", iconSize: [24, 24], iconAnchor: [12, 12],
      html: '<div class="tractor-dot-wrapper"><div class="tractor-dot-pulse"></div><div class="tractor-dot-core"></div></div>'
    });
  }

  function init() {
    lastLatLng = cfg.initial.slice();
    map = L.map("map", { center: cfg.initial, zoom: cfg.zoom, zoomControl: false, maxZoom: 21 });
    L.control.zoom({ position: "bottomright" }).addTo(map);

    streetLayer = makeLayer(cfg.streetLayers[0]);
    satLayer = makeLayer(cfg.satelliteLayer);
    streetLayer.addTo(map);

    trail = L.polyline([], { color: "#22c55e", weight: 3, opacity: 0.75 }).addTo(map);
    engateLayer = L.layerGroup().addTo(map);
    marker = L.marker(cfg.initial, { icon: tractorIcon(), keyboard: false, zIndexOffset: 1000 }).addTo(map);

    map.on("dragstart", () => { follow = false; });

    // Corrige o mapa "cortado/cinza" quando o container muda de tamanho
    const el = document.getElementById("map");
    if (window.ResizeObserver) new ResizeObserver(() => map.invalidateSize()).observe(el);
    window.addEventListener("load", () => map.invalidateSize());
    setTimeout(() => map.invalidateSize(), 300);
  }

  // Move o marcador com interpolação (sem CSS transition, que travava o zoom/arrasto)
  function moveTo(lat, lon) {
    const target = [lat, lon];
    lastLatLng = target;

    if (!hasFirstFix) {                       // primeiro fix: pula direto para o local real
      hasFirstFix = true;
      marker.setLatLng(target);
      map.setView(target, cfg.zoom, { animate: false });
    } else {
      const from = marker.getLatLng();
      const t0 = performance.now();
      cancelAnimationFrame(animFrame);
      const step = now => {
        const k = Math.min(1, (now - t0) / cfg.moveMs);
        const p = [from.lat + (lat - from.lat) * k, from.lng + (lon - from.lng) * k];
        marker.setLatLng(p);
        if (follow && !map._animatingZoom) map.panTo(p, { animate: false });
        if (k < 1) animFrame = requestAnimationFrame(step);
      };
      animFrame = requestAnimationFrame(step);
    }

    const last = trailPts[trailPts.length - 1];
    if (!last || Math.abs(last[0] - lat) > 1e-7 || Math.abs(last[1] - lon) > 1e-7) {
      trailPts.push(target);
      if (trailPts.length > cfg.trailMax) trailPts.shift();
      trail.setLatLngs(trailPts);
    }
  }

  function setStale(isStale) {
    const el = marker && marker.getElement();
    const dot = el && el.querySelector(".tractor-dot-wrapper");
    if (dot) dot.classList.toggle("stale", isStale);
  }

  function toggleSatellite() {
    if (isSatellite) {
      map.removeLayer(satLayer);
      streetLayer.addTo(map);
    } else {
      map.removeLayer(streetLayer);
      satLayer.addTo(map);
    }
    isSatellite = !isSatellite;
    return isSatellite;
  }

  function center() {
    follow = true;
    map.setView(lastLatLng, Math.max(map.getZoom(), 16), { animate: true });
  }

  function addEngate(ev) {
    const m = L.circleMarker(lastLatLng, {
      radius: 6, color: "#38bdf8", fillColor: "#0284c7", fillOpacity: 0.9
    }).bindPopup(`<strong>Engate:</strong> ${ev.name}<br><small>${ev.uid}</small>`);
    engateLayer.addLayer(m);
    m.openPopup();
    const layers = engateLayer.getLayers();
    if (layers.length > cfg.engateMax) engateLayer.removeLayer(layers[0]);
  }

  return { init, moveTo, setStale, toggleSatellite, center, addEngate };
})();
