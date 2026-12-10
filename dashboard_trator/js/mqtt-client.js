// =====================================================================
// mqtt-client.js — recebe os dados do servidor.py (que fala MQTT na
// porta 1883 com o broker) por Server-Sent Events e entrega ao Router.
// =====================================================================
window.MqttLink = (() => {
  let es = null;

  function connect() {
    if (es) es.close();
    Store.setLink("connecting");
    es = new EventSource("/events");

    // estado da ligação servidor.py <-> broker
    es.addEventListener("link", e => {
      const d = JSON.parse(e.data);
      Store.setLink(d.state, d.detail || "");
    });
    es.addEventListener("msg", e => {
      const d = JSON.parse(e.data);
      Router.dispatch(d.topic, d.payload);
    });
    // O EventSource reconecta sozinho quando o servidor volta
    es.onerror = () => Store.setLink("error", "servidor.py parado?");
  }

  function disconnect() {
    if (es) { es.close(); es = null; }
    Store.setLink("idle");
  }

  return { connect, disconnect, isActive: () => !!es };
})();
