// =====================================================================
// router.js — recebe (tópico, texto), escolhe o parser e grava no Store.
// Usado pelo cliente MQTT.
// =====================================================================
window.Router = (() => {
  const normUid = u => String(u).trim().toUpperCase().replace(/[:-]/g, " ");

  // O Mega só manda o UID. Aqui vira o nome do implemento (config.json -> rfid_tags)
  // e, quando aparece uma tag nova, gera o evento de engate (marcador no mapa).
  function resolveRfid(data) {
    if (!("uid" in data)) return null;
    const uid = data.uid ? normUid(data.uid) : "";
    data.uid = uid;
    if (!uid) { data.engate = "Nenhum"; return null; }

    const known = CONFIG.rfidTags[uid];
    data.engate = known || "Desconhecido";
    const changed = uid !== Store.data.uid;
    return changed ? { name: data.engate, uid } : null;
  }

  function dispatch(topic, raw) {
    Store.log(topic, raw);

    const route = CONFIG.mqtt.routes.find(r => r.topic === topic);
    if (!route) return;

    const parse = Parsers[route.parser];
    if (!parse) { console.warn("Parser inexistente:", route.parser); return; }

    const result = parse(raw);
    if (!result) { console.warn("Mensagem ignorada em", topic, raw); return; }

    let engateEvent = result.engateEvent || null;
    if (result.data) {
      engateEvent = resolveRfid(result.data) || engateEvent;
    }

    if (result.online !== undefined) Store.setOnline(result.online);
    if (result.data) Store.applyData(result.data);
    if (engateEvent) Store.pushEngate(engateEvent);
  }

  return { dispatch };
})();
