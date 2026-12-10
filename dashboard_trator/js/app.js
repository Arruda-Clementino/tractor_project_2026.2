// =====================================================================
// app.js — carrega config.json, liga botões, watchdog e conexão.
// =====================================================================
(async function () {
  const $ = id => document.getElementById(id);

  // 1. Lê o config.json (servido pelo servidor.py)
  let cfg;
  try {
    const r = await fetch("config.json", { cache: "no-store" });
    if (!r.ok) throw new Error(r.status);
    cfg = await r.json();
  } catch (e) {
    $("statusText").textContent = "Abra pelo INICIAR.bat / iniciar.sh (servidor.py)";
    $("statusPill").className = "status-pill offline";
    return;
  }
  CONFIG.mqtt.routes = cfg.topics;
  if (cfg.stale_after_ms) CONFIG.staleAfterMs = cfg.stale_after_ms;
  if (cfg.map) Object.assign(CONFIG.map, cfg.map);
  CONFIG.rfidTags = {};
  for (const [uid, nome] of Object.entries(cfg.rfid_tags || {}))
    CONFIG.rfidTags[uid.trim().toUpperCase()] = nome;

  // 2. Inicia mapa e tela
  MapView.init();
  UI.init();
  $("brokerUrl").value = `${cfg.broker.host}:${cfg.broker.port}`;

  // 3. Botões
  $("btnConnect").addEventListener("click", () => {
    if (Store.link === "idle") {
      MqttLink.connect();
    } else {
      MqttLink.disconnect();
    }
  });

  $("btnSaveLog").addEventListener("click", UI.saveLog);
  $("btnClearLog").addEventListener("click", UI.clearLog);

  $("btnLayer").addEventListener("click", () => {
    $("btnLayer").textContent = MapView.toggleSatellite() ? "Mapa" : "Satélite";
  });
  $("btnCenter").addEventListener("click", MapView.center);

  // Watchdog: reavalia "dados obsoletos" a cada segundo
  setInterval(() => Store.emit("health"), 1000);

  // 4. Conecta
  MqttLink.connect();
})();
