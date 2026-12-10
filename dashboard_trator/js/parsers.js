// =====================================================================
// parsers.js — transforma o texto de cada mensagem em um "patch" de dados.
// Não mexe em tela nem em MQTT. Os nomes aceitos ficam em CONFIG.fields.
// Cada parser devolve: { data?, online?, engateEvent? } ou null.
// =====================================================================
window.Parsers = (() => {

  function parseJson(raw) {
    try { return JSON.parse(raw); } catch (e) { return null; }
  }

  // Achata objetos aninhados guardando o caminho E o nome da folha (minúsculo):
  // {"dht":{"temp":1}} => {"dht.temp":1, "temp":1}   (na colisão, o 1º vence)
  function flatten(obj, prefix = "", out = {}) {
    for (const k of Object.keys(obj)) {
      const v = obj[k], key = k.toLowerCase();
      const path = prefix ? prefix + "." + key : key;
      if (v && typeof v === "object" && !Array.isArray(v)) flatten(v, path, out);
      else {
        out[path] = v;
        if (!(key in out)) out[key] = v;
      }
    }
    return out;
  }

  const toNum = v => {
    if (v === null || v === undefined || v === "") return null;
    const n = Number(v);
    return Number.isFinite(n) ? n : null;
  };
  const toBool = v => v === true || v === 1 || v === "1" || String(v).toLowerCase() === "true";
  const NUM_KEYS = ["tempDht", "tempBmp", "humidity", "pressure", "speedKmh", "satellites", "lat", "lon", "altM"];

  // Lê só os campos presentes, usando a lista de apelidos do CONFIG
  function readSchema(flat, schemaName) {
    const schema = CONFIG.fields[schemaName];
    const out = {};
    for (const key of Object.keys(schema)) {
      for (const alias of schema[key]) {
        if (alias.toLowerCase() in flat) {
          const v = flat[alias.toLowerCase()];
          if (NUM_KEYS.includes(key)) out[key] = toNum(v);
          else if (key === "fix") out[key] = toBool(v);
          else out[key] = v === null || v === undefined ? null : String(v);
          break;
        }
      }
    }
    return out;
  }

  // Posição só vale com lat/lon reais; sem fix mantém a última posição conhecida
  function normalizeGps(out) {
    if (!("lat" in out || "lon" in out || "fix" in out)) return;
    const hasPos = out.lat !== null && out.lat !== undefined &&
                   out.lon !== null && out.lon !== undefined &&
                   !(out.lat === 0 && out.lon === 0);
    if (!("fix" in out)) out.fix = hasPos;
    if (out.fix && !hasPos) out.fix = false;
    if (!out.fix) {                       // sem fix: mantém a última posição, zera o resto
      delete out.lat; delete out.lon;
      out.altM = null; out.speedKmh = null;
    }
  }

  function dataParser(schemaName) {
    return raw => {
      const obj = parseJson(raw);
      if (!obj || typeof obj !== "object") return null;
      const out = readSchema(flatten(obj), schemaName);
      normalizeGps(out);
      return Object.keys(out).length ? { data: out } : null;
    };
  }

  const parsers = {
    merge: dataParser("merge"),
    dht:   dataParser("dht"),
    bmp:   dataParser("bmp"),
    gps:   dataParser("gps"),

    // RFID: {"uid":"E6 FF EF 73"} (uid vazio = sem tag). O nome do implemento
    // é descoberto pelo Router usando CONFIG.rfidTags (config.json).
    rfid(raw) {
      const obj = parseJson(raw);
      let out = {};
      if (obj && typeof obj === "object") {
        out = readSchema(flatten(obj), "rfid");
      } else {
        const txt = String(raw).trim();   // texto puro: UID "AA BB CC DD" ou nome
        if (/^[0-9a-f]{2}([ :-][0-9a-f]{2})+$/i.test(txt)) out.uid = txt;
        else if (txt) out.engate = txt;
      }
      return Object.keys(out).length ? { data: out } : null;
    },

    // "online"/"offline" em texto puro, ou JSON {"online":true} / {"status":"online"}
    status(raw) {
      const txt = String(raw).trim().toLowerCase();
      if (["online", "1", "true"].includes(txt)) return { online: true };
      if (["offline", "0", "false"].includes(txt)) return { online: false };
      const obj = parseJson(raw);
      if (obj && typeof obj === "object") {
        if (typeof obj.online === "boolean") return { online: obj.online };
        if (typeof obj.status === "string") return { online: obj.status.toLowerCase() === "online" };
      }
      return null;
    }
  };

  return parsers;
})();
