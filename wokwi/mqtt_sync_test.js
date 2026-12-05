const mqtt = require("mqtt");

const TOPIC = "kandang/esp32/kontrol";
const TOPIC_CMD = TOPIC + "/cmd";
const HOST = "wss://broker.emqx.io:8084/mqtt";

const results = {
  brokerConnect: false,
  subscribeOk: false,
  esp32PublishHeard: false,
  cmdPublishHeard: false,
  parseOk: false,
  errors: [],
};

const web = mqtt.connect(HOST, {
  clientId: "web-test-" + Math.random().toString(16).slice(2, 8),
  clean: true,
  connectTimeout: 12000,
});
const esp = mqtt.connect(HOST, {
  clientId: "esp-test-" + Math.random().toString(16).slice(2, 8),
  clean: true,
  connectTimeout: 12000,
});

let done = false;
function finish() {
  if (done) return;
  done = true;
  try {
    web.end(true);
  } catch (_) {}
  try {
    esp.end(true);
  } catch (_) {}
  console.log(JSON.stringify(results, null, 2));
  const ok =
    results.brokerConnect &&
    results.subscribeOk &&
    results.esp32PublishHeard &&
    results.cmdPublishHeard &&
    results.parseOk;
  console.log(ok ? "RESULT: PASS (broker+topic sync OK)" : "RESULT: FAIL");
  process.exit(ok ? 0 : 1);
}

setTimeout(() => {
  results.errors.push("timeout 20s");
  finish();
}, 20000);

let webReady = false;
let espReady = false;

function maybeStart() {
  if (!webReady || !espReady) return;
  results.brokerConnect = true;

  const espPayload = JSON.stringify({
    source: "ESP32",
    temp: 31.5,
    hum: 66,
    gas: 210,
    setpoint: 30,
  });
  esp.publish(TOPIC, espPayload);

  const webPayload = JSON.stringify({
    source: "WEB",
    mode: "AUTO",
    setpoint: 30,
    maxTemp: 32,
    maxGas: 300,
    fan: 1,
    servo: 90,
    buzzer: 0,
    timestamp: new Date().toISOString(),
  });
  web.publish(TOPIC_CMD, webPayload);
}

web.on("connect", () => {
  web.subscribe(TOPIC, (err) => {
    if (err) {
      results.errors.push("web subscribe: " + err.message);
      finish();
      return;
    }
    results.subscribeOk = true;
    webReady = true;
    maybeStart();
  });
});

web.on("message", (_topic, message) => {
  try {
    const data = JSON.parse(message.toString());
    const fromEsp =
      data.source === "ESP32" ||
      (data.temp !== undefined && data.gas !== undefined && data.source !== "WEB");
    if (fromEsp) {
      results.esp32PublishHeard = true;
      results.parseOk =
        Number(data.temp) === 31.5 &&
        Number(data.hum) === 66 &&
        Number(data.gas) === 210 &&
        Number(data.setpoint) === 30;
    }
  } catch (e) {
    results.errors.push("parse: " + e.message);
  }
  if (results.esp32PublishHeard && results.cmdPublishHeard && results.parseOk) finish();
});

web.on("error", (e) => results.errors.push("web err: " + e.message));

esp.on("connect", () => {
  esp.subscribe(TOPIC_CMD, (err) => {
    if (err) {
      results.errors.push("esp subscribe: " + err.message);
      finish();
      return;
    }
    espReady = true;
    maybeStart();
  });
});

esp.on("message", (_topic, message) => {
  try {
    const msg = message.toString();
    const manualMode = msg.indexOf('"mode":"MANUAL"') !== -1;
    const fan1 = msg.indexOf('"fan":1') !== -1;
    const servo90 = msg.indexOf('"servo":90') !== -1;
    if (!manualMode && fan1 && servo90) results.cmdPublishHeard = true;
  } catch (e) {
    results.errors.push("cmd parse: " + e.message);
  }
  if (results.esp32PublishHeard && results.cmdPublishHeard && results.parseOk) finish();
});

esp.on("error", (e) => results.errors.push("esp err: " + e.message));
