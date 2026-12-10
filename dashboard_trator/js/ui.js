// =====================================================================
// ui.js — escreve no HTML. Os IDs dos elementos ficam todos aqui em cima.
// Para adicionar um novo valor na tela: 1 linha em FIELDS + 1 elemento no HTML.
// =====================================================================
window.UI = (() => {
  const $ = id => document.getElementById(id);
  const has = v => v !== null && v !== undefined;
  const num = (v, dec, unit, empty) => has(v) ? `${Number(v).toFixed(dec)} ${unit}` : empty;
  const cap = s => s ? s.charAt(0).toUpperCase() + s.slice(1) : s;

  // id do elemento : como formatar a partir de Store.data
  const FIELDS = {
    valTemp:      d => num(has(d.tempDht) ? d.tempDht : d.tempBmp, 1, "°C", "-- °C"),
    subTempBmp:   d => has(d.tempBmp) ? `BMP280: ${Number(d.tempBmp).toFixed(1)} °C` : "BMP280: -- °C",
    valHumidity:  d => num(d.humidity, 1, "%", "-- %"),
    valPressure:  d => num(d.pressure, 1, "hPa", "-- hPa"),
    valSpeed:     d => num(d.speedKmh, 2, "km/h", "-- km/h"),
    valEngate:    d => has(d.engate) && d.engate !== "" ? cap(d.engate) : "--",
    valCoords:    d => d.fix && has(d.lat) && has(d.lon)
                         ? `${d.lat.toFixed(6)}, ${d.lon.toFixed(6)}`
                         : (Store.lastPacketAt !== null ? "Aguardando Fix GPS..." : "--, --"),
    subGpsSats:   d => has(d.satellites)
                         ? `Satélites: ${d.satellites} ${d.fix ? "(Fix OK)" : "(Sem Fix)"}`
                         : (Store.lastPacketAt !== null ? (d.fix ? "GPS: Fix OK" : "GPS: Sem Fix") : "Satélites: --"),
    valAltitude:  d => num(d.altM, 1, "m", "-- m")
  };

  function renderData(d) {
    for (const id of Object.keys(FIELDS)) {
      const el = $(id);
      if (el) el.textContent = FIELDS[id](d);
    }
    if (d.fix && has(d.lat) && has(d.lon)) MapView.moveTo(d.lat, d.lon);
  }

  // Estado geral: pill de status, banner e cor da moldura
  function renderHealth(s) {
    const pill = $("statusPill"), text = $("statusText");
    const frame = $("mainFrame"), banner = $("staleBanner"), msg = $("staleMsg");
    let cls = "", label = "", warn = false, warnMsg = "";

    const linked = s.link === "connected";

    if (!linked && s.link === "connecting") { cls = ""; label = "Conectando ao broker..."; }
    else if (!linked && s.link === "error") { cls = "offline"; label = "Erro de conexão" + (s.linkDetail ? ` (${s.linkDetail})` : ""); }
    else if (!linked) { cls = ""; label = "Desconectado"; warn = s.lastPacketAt !== null; warnMsg = "Desconectado do broker — mostrando o último valor"; }
    else if (s.tractorOnline === false) {
      cls = "offline"; label = "Trator Offline (LWT)"; warn = true;
      warnMsg = "Trator offline — mostrando o último valor";
    }
    else if (s.lastPacketAt === null) { cls = "live"; label = "Conectado • Aguardando dados"; }
    else {
      const ms = Date.now() - s.lastPacketAt;
      if (ms > CONFIG.staleAfterMs) {
        const secs = Math.floor(ms / 1000);
        cls = "stale"; label = `Dados Obsoletos (${secs}s)`; warn = true;
        warnMsg = `Dados obsoletos — sem atualização há ${secs}s`;
      } else {
        cls = "live"; label = "Ao Vivo • Recebendo";
      }
    }

    pill.className = "status-pill " + cls;
    text.textContent = label;
    frame.classList.toggle("stale-warning", warn);
    frame.classList.toggle("stale-mode", warn);
    banner.classList.toggle("visible", warn);
    msg.textContent = warnMsg;
    MapView.setStale(warn);

    const btn = $("btnConnect");
    const on = s.link !== "idle";
    btn.textContent = on ? "Desconectar" : "Conectar";
    btn.classList.toggle("primary", !on);
  }

  // ---- Mensagens recebidas ----
  // Na tela aparecem só as últimas 40 (mais nova primeiro); o histórico completo
  // (até LOG_MAX mensagens, mais antiga primeiro, sem cortar o texto) é o que vai para o .txt.
  const LOG_MAX = 5000, LOG_VISIBLE = 40;
  const history = [];
  const pad = n => String(n).padStart(2, "0");
  const stamp = d => `${d.getFullYear()}-${pad(d.getMonth() + 1)}-${pad(d.getDate())} ` +
                     `${pad(d.getHours())}:${pad(d.getMinutes())}:${pad(d.getSeconds())}`;

  function renderLog({ topic, raw }) {
    const now = new Date();
    history.push({ at: now, topic, raw: String(raw) });
    if (history.length > LOG_MAX) history.shift();
    drawLog();
  }

  function drawLog() {
    const shown = history.slice(-LOG_VISIBLE).reverse().map(m =>
      `${m.at.toLocaleTimeString("pt-BR")}  ${m.topic}  ${m.raw.slice(0, 300)}`);
    $("debugLog").textContent = shown.length ? shown.join("\n") : "Nenhuma mensagem ainda.";
    $("logCount").textContent = `${history.length} ${history.length === 1 ? "mensagem" : "mensagens"}`;
    $("btnSaveLog").disabled = history.length === 0;
  }

  function saveLog() {
    if (!history.length) return;
    const head = [
      "Dashboard do Trator — mensagens recebidas",
      `Exportado em: ${stamp(new Date())}`,
      `Total: ${history.length} mensagem(ns)`,
      "=".repeat(60), ""
    ];
    const body = history.map(m => `[${stamp(m.at)}] ${m.topic}\n${m.raw}\n`);
    const blob = new Blob([head.concat(body).join("\n")], { type: "text/plain;charset=utf-8" });
    const n = new Date();
    const a = document.createElement("a");
    a.href = URL.createObjectURL(blob);
    a.download = `mensagens_trator_${n.getFullYear()}${pad(n.getMonth() + 1)}${pad(n.getDate())}_` +
                 `${pad(n.getHours())}${pad(n.getMinutes())}${pad(n.getSeconds())}.txt`;
    document.body.appendChild(a);
    a.click();
    a.remove();
    setTimeout(() => URL.revokeObjectURL(a.href), 1000);
  }

  function clearLog() {
    history.length = 0;
    drawLog();
  }

  function init() {
    Store.subscribe((type, payload, s) => {
      if (type === "data") { renderData(s.data); renderHealth(s); }
      else if (type === "health") renderHealth(s);
      else if (type === "engate") MapView.addEngate(payload);
      else if (type === "log") renderLog(payload);
    });
    renderData(Store.data);
    renderHealth(Store);
    drawLog();
  }

  return { init, saveLog, clearLog };
})();
