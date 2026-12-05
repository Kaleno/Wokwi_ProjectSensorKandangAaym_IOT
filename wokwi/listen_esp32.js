const mqtt = require("mqtt");

const HOST = "wss://broker.emqx.io:8084/mqtt";
const TOPIC = "kandang/esp32/kontrol";
const WAIT_MS = 25000;

const seen = [];
const client = mqtt.connect(HOST, {
  clientId: "listen-esp-" + Math.random().toString(16).slice(2, 8),
  clean: true,
  connectTimeout: 12000,
  protocolVersion: 4,
  keepalive: 30,
});

let connected = false;

client.on("connect", () => {
  connected = true;
  console.log("BROKER: connected");
  client.subscribe(TOPIC, (err) => {
    if (err) {
      console.log("SUBSCRIBE_FAIL:", err.message);
      process.exit(1);
    }
    console.log("SUBSCRIBE: ok ->", TOPIC);
    console.log("LISTENING", WAIT_MS / 1000, "s for live ESP32/Wokwi publish...");
  });
});

client.on("message", (topic, message) => {
  const raw = message.toString();
  let parsed = null;
  try {
    parsed = JSON.parse(raw);
  } catch (_) {}
  const entry = {
    at: new Date().toISOString(),
    topic,
    raw,
    source: parsed && parsed.source,
    temp: parsed && parsed.temp,
    hum: parsed && parsed.hum,
    gas: parsed && parsed.gas,
    setpoint: parsed && parsed.setpoint,
  };
  seen.push(entry);
  console.log("MSG:", JSON.stringify(entry));
});

client.on("error", (e) => console.log("ERROR:", e.message));

setTimeout(() => {
  try {
    client.end(true);
  } catch (_) {}
  const espMsgs = seen.filter(
    (m) =>
      m.source === "ESP32" ||
      (m.temp !== undefined && m.gas !== undefined && m.source !== "WEB")
  );
  console.log("--- SUMMARY ---");
  console.log(
    JSON.stringify(
      {
        brokerConnected: connected,
        totalMessages: seen.length,
        esp32LikeMessages: espMsgs.length,
        wokwiLiveDetected: espMsgs.length > 0,
        lastPayload: espMsgs.length ? espMsgs[espMsgs.length - 1].raw : null,
      },
      null,
      2
    )
  );
  process.exit(0);
}, WAIT_MS);
