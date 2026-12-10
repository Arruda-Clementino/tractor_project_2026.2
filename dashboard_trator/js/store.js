// =====================================================================
// store.js — guarda o estado atual e avisa quem estiver interessado.
// Ninguém mexe no HTML aqui; só dados.
// =====================================================================
window.Store = (() => {
  const listeners = [];

  const store = {
    data: {
      tempDht: null, tempBmp: null, humidity: null, pressure: null,
      speedKmh: null, satellites: null,
      fix: false, lat: null, lon: null, altM: null,
      engate: null, uid: ""
    },
    link: "idle",          // idle | connecting | connected | error
    linkDetail: "",
    tractorOnline: null,   // null = desconhecido | true | false (Last Will)
    lastPacketAt: null,    // quando chegou o último pacote de DADOS

    subscribe(fn) { listeners.push(fn); },
    emit(type, payload) { listeners.forEach(fn => fn(type, payload, store)); },

    // patch = só os campos que chegaram nesta mensagem
    applyData(patch) {
      Object.assign(store.data, patch);
      store.lastPacketAt = Date.now();
      store.tractorOnline = true;     // chegou dado => trator está vivo
      store.emit("data", patch);
    },
    setOnline(online) {
      store.tractorOnline = online;
      store.emit("health");
    },
    setLink(link, detail = "") {
      store.link = link;
      store.linkDetail = detail;
      store.emit("health");
    },
    pushEngate(ev) { store.emit("engate", ev); },
    log(topic, raw) { store.emit("log", { topic, raw }); }
  };

  return store;
})();
