// =====================================================================
// config.js — ajustes "avançados":
//   • novo nome de campo no JSON → CONFIG.fields
//   • provedores de tiles do mapa → CONFIG.map
// Broker, porta, tópicos, tempo de obsoleto e posição inicial → config.json
// =====================================================================
window.CONFIG = {

  // Broker, porta, tópicos, tempo de "obsoleto" e posição inicial do mapa
  // ficam no arquivo config.json (carregado em app.js).
  mqtt: { routes: [] },
  rfidTags: {},                // UID -> nome do implemento (vem do config.json)
  staleAfterMs: 5000,

  // ---------------- Nomes aceitos para cada campo do JSON ----------------
  // chave interna : [nomes possíveis; o primeiro que existir vale].
  // "dht.temp" = caminho dentro do JSON (objeto "dht", campo "temp").
  // Se o firmware mudar um nome, é só acrescentar na lista.
  fields: {
    // Formato atual do Mega (Fusion.cpp):
    // {"dht":{"temp","umid"},"bmp":{"pressao","temp"},"gps":{"lat","lng","alt_m","speed_kmh"},"rfid":{"uid"}}
    merge: {
      tempDht:   ["dht.temp", "temp_dht_c", "temp_dht", "dht_temp", "temperatura"],
      humidity:  ["dht.umid", "humidity_pct", "humidity", "umidade", "hum"],
      tempBmp:   ["bmp.temp", "temp_bmp_c", "temp_bmp", "bmp_temp"],
      pressure:  ["bmp.pressao", "pressure_hpa", "pressure", "pressao", "pressão"],
      speedKmh:  ["gps.speed_kmh", "speed_kmh", "speed", "velocidade"],
      satellites:["gps.satellites", "satellites", "sats", "satelites"],
      fix:       ["gps.fix", "fix"],
      lat:       ["gps.lat", "lat", "latitude"],
      lon:       ["gps.lng", "gps.lon", "lng", "lon", "longitude"],
      altM:      ["gps.alt_m", "alt_m", "alt", "altitude", "elevacao"],
      uid:       ["rfid.uid", "uid"],
      engate:    ["engate_rfid", "engate", "implemento"]
    },
    // Tópicos individuais (payload = só o objeto do sensor, ou o JSON completo)
    dht: {
      tempDht:  ["dht.temp", "temp_dht_c", "temp_c", "temperature", "temperatura", "temp", "t"],
      humidity: ["dht.umid", "umid", "humidity_pct", "humidity", "umidade", "hum", "h"]
    },
    bmp: {
      tempBmp:  ["bmp.temp", "temp_bmp_c", "temp_c", "temperature", "temperatura", "temp", "t"],
      pressure: ["bmp.pressao", "pressure_hpa", "pressure", "pressao", "pressão", "press", "p"]
    },
    gps: {
      fix:       ["gps.fix", "fix"],
      lat:       ["gps.lat", "lat", "latitude"],
      lon:       ["gps.lng", "gps.lon", "lng", "lon", "longitude"],
      altM:      ["gps.alt_m", "alt_m", "alt", "altitude", "elevacao"],
      speedKmh:  ["gps.speed_kmh", "speed_kmh", "speed", "velocidade"],
      satellites:["gps.satellites", "satellites", "sats", "satelites"]
    },
    rfid: {
      uid:    ["rfid.uid", "uid", "id"],
      engate: ["engate_rfid", "engate", "implemento", "nome", "name", "tag"]
    }
  },

  // ---------------- Mapa ----------------
  map: {
    initial: [-7.230712, -35.881124],  // sobrescrito pelo config.json
    zoom: 18,                          // sobrescrito pelo config.json
    moveMs: 500,        // suavização do movimento do marcador
    trailMax: 300,      // pontos do rastro
    engateMax: 50,      // marcadores de RFID mantidos

    // Mapa de ruas: tenta na ordem; se um provedor falhar, passa para o próximo.
    // (O tile.openstreetmap.org foi o que devolveu "Access blocked" — fica por último.)
    streetLayers: [
      {
        name: "CARTO Dark",
        url: "https://{s}.basemaps.cartocdn.com/dark_all/{z}/{x}/{y}{r}.png",
        subdomains: "abcd", maxNativeZoom: 20,
        attribution: "&copy; OpenStreetMap contributors &copy; CARTO"
      },
      {
        name: "Esri Ruas",
        url: "https://server.arcgisonline.com/ArcGIS/rest/services/World_Street_Map/MapServer/tile/{z}/{y}/{x}",
        subdomains: "", maxNativeZoom: 19,
        attribution: "&copy; Esri"
      },
      {
        name: "OpenStreetMap",
        url: "https://tile.openstreetmap.org/{z}/{x}/{y}.png",
        subdomains: "", maxNativeZoom: 19,
        attribution: "&copy; OpenStreetMap contributors"
      }
    ],
    satelliteLayer: {
      name: "Esri Satélite",
      url: "https://server.arcgisonline.com/ArcGIS/rest/services/World_Imagery/MapServer/tile/{z}/{y}/{x}",
      subdomains: "", maxNativeZoom: 19,
      attribution: "&copy; Esri, Maxar, Earthstar Geographics"
    }
  }
};
