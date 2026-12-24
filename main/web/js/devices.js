const plcNumbers = [
  "format",
  "enabled",
  "interval",
  "timeout",
  "mqtt",
  "broker_port",
  "qos",
  "retain",
  "socketio",
  "opc",
  "opc_port",
];
const plcStrings = ["device", "group", "broker", "topic", "user", "socket_url", "event"];
const defaults = {
  format: 0,
  enabled: 0,
  devices: [],
  interval: 2000,
  timeout: 1000,
  mqtt: 0,
  broker_port: 1883,
  qos: 0,
  retain: 0,
  socketio: 0,
  opc: 0,
  opc_port: 4840,
  device: "PLC01",
  group: "data",
  broker: "",
  topic: "dbi/PLC01",
  user: "",
  socket_url: "",
  event: "telemetry",
  points: [],
};
const tbody = $("points").tBodies[0];
let basePlc = "", baseRevision = 0;
const scanFields = ({enabled, interval, timeout, devices, points}) =>
  ({enabled, interval, timeout, devices, points});
function compact(plc) {
  if (plc.points.length <= 16) return plc;
  return { ...plc, points: plc.points.map(p =>
    JSON.stringify([p.key, p.owner, ...pointFields.slice(1).map(k => p[k])])) };
}
function readPlc() {
  const c = {};
  for (const k of plcNumbers) c[k] = $(k).value === "" ? null : +$(k).value;
  for (const k of plcStrings) c[k] = $(k).value.trim();
  c.password = $("mqttPass").value;
  c.token = $("token").value;
  c.clearPassword = $("clearPassword").value === "1";
  captureDevice();
  c.devices = drafts.map(({ points, ...device }) => device);
  c.points = drafts.flatMap((d, owner) => d.points.map((p) => ({ ...p, owner })));
  return c;
}
let drafts = [],
  selected = -1;
// IDs match points.h and are persisted in the existing source field.
const mbAreas = ["01 · Coil", "02 · DI", "03 · HR", "04 · IR"];
const profiles = {};
function profile(id, name, port, areas, limits, hint) {
  profiles[id] = { name, port, areas, limits, hint };
  $("source").add(new Option(name, id));
}
const mbHint = "Offset từ 0 · 40001 = FC03 offset 0";
profile(1, "Modbus TCP · Wi-Fi", 502, mbAreas, [], mbHint);
profile(3, "Modbus RTU · RS485", 0, mbAreas, [], mbHint);
profile(2, "Modbus RTU · RS232", 0, mbAreas, [], mbHint);
profile(14, "Siemens S7 · TCP", 102, [,, "DB"], [,,32768],
  "Rack 0, slot 1 · DB chuẩn cho phép đọc PUT/GET · Offset theo word, DBW10 nhập 5");
profile(13, "Mitsubishi MC 3E · TCP", 5000, [,, "D"], [],
  "MC 3E Binary · D100 nhập 100 · Cổng theo cấu hình PLC");
profile(12, "Omron FINS · TCP", 9600, [,, "DM", "CIO"], [,,32768,6144],
  "Tự nhận node · DM0–32767, CIO0–6143 · D100 chọn DM và nhập 100");
function modbusPair(id, name, areas, limits, hint) {
  profile(id, name + " · Modbus TCP", 502, areas, limits, hint);
  profile(id+1, name + " · RTU RS485", 0, areas, limits, hint);
}
modbusPair(4, "Delta DVP", ["M",, "D"], [1536,,5000], "M0–1535, D0–4999 · D100 nhập 100");
for (const [id, name] of [[6, "Inovance H3U"], [8, "Xinje XC"]])
  modbusPair(id, name, ["M", "X", "D"], [4000,128,8000],
    "M0–3999, D0–7999 · X nhập chỉ số thập phân 0–127 (X10 bát phân nhập 8)");
modbusPair(10, "Samkoon", mbAreas, [], "Samkoon ở chế độ Modbus slave/server · Nhập offset từ 0 theo bảng ánh xạ của PLC");
const busIndex = src => profiles[src].port ? -1 : src === 2 ? 0 : 1;
const transport = src => src >= 12 ? src : busIndex(src) + 2;
const fixedUnit = src => src === 12 || src === 13;
function addressOK(src, p) {
  const {areas, limits} = profiles[src];
  return areas[p.fc-1] && Number.isInteger(p.offset) && p.offset >= 0 && p.offset + words(p) <= (limits[p.fc-1] || 65536);
}
$("source").oninput = () => {
  const src = +$("source").value, old = drafts[selected].source;
  const rows = readRows();
  if (rows.some(p => !profiles[src].areas[p.fc-1])) {
    $("source").value = old;
    say("Có điểm thuộc vùng nhớ không hỗ trợ. Hãy đổi vùng hoặc thêm thiết bị mới.");
    return;
  }
  if (profiles[src].port && profiles[src].port !== profiles[old].port)
    $("plcPort").value = profiles[src].port;
  if (fixedUnit(src)) $("unit").value = 1;
  tbody.replaceChildren();
  rows.forEach(addPoint);
};
function captureDevice() {
  if (selected < 0) return;
  drafts[selected] = {
    name: $("deviceName").value.trim(),
    source: +$("source").value,
    unit: +$("unit").value,
    host: $("plcHost").value.trim(),
    port: +$("plcPort").value,
    points: readRows(),
  };
}
function selectDevice(i) {
  selected = i;
  const d = drafts[i];
  $("deviceForm").hidden = $("registerEditor").hidden = $("removeDevice").hidden = !d;
  $("noDevices").hidden = !!d;
  $("newDevice").disabled = drafts.length >= 16;
  $("deviceList").replaceChildren(...drafts.map((_, j) => new Option("", j)));
  $("deviceList").value = i;
  $("points").parentElement.scrollTo(0, 0);
  tbody.replaceChildren();
  if (!d) {
    $("deviceVisualList").replaceChildren();
    return;
  }
  $("deviceName").value = d.name;
  $("source").value = d.source;
  $("unit").value = d.unit;
  $("plcHost").value = d.host;
  $("plcPort").value = d.port;
  d.points.forEach(addPoint);
}
$("deviceList").onchange = () => {
  captureDevice();
  selectDevice(+$("deviceList").value);
  dirty();
};
$("newDevice").onclick = () => {
  captureDevice();
  let n = 1;
  while (drafts.some((d) => d.name === "PLC" + n)) n++;
  const prev = drafts[selected];
  drafts.push({
    name: "PLC" + n,
    source: prev?.source || 1,
    host: prev?.host || "",
    port: prev?.port || 502,
    unit: prev && !fixedUnit(prev.source) && prev.unit < 247 ? prev.unit + 1 : 1,
    points: [],
  });
  if (drafts.length === 1) $("enabled").value = 1;
  selectDevice(drafts.length - 1);
  dirty();
};
$("assignBus").onclick = () => {
  const i = busIndex(+$("source").value);
  $("mode" + i).value = 3;
  sync(i);
  dirty();
  say("Đã chuyển " + names[i] + " sang đọc RTU. Kiểm tra baud, parity và bit dừng ở Cổng nối tiếp.");
};
$("removeDevice").onclick = () => {
  if (!confirm("Xóa thiết bị " + $("deviceName").value + " và các thanh ghi của nó khỏi bản nháp?")) return;
  drafts.splice(selected, 1);
  if (!drafts.length) $("enabled").value = 0;
  selectDevice(Math.min(selected, drafts.length - 1));
  dirty();
};
function readRows() {
  return [...tbody.rows].map((row) =>
    Object.fromEntries(
      [...row.querySelectorAll("[data-k]")].map((el) => [
        el.dataset.k,
        el.dataset.k === "key" ? el.value.trim() : el.value === "" ? null : +el.value,
      ]),
    ),
  );
}
function addPoint(p) {
  const row = tbody.insertRow();
  for (const k of pointFields) {
    const options = {
      fc: profiles[+$("source").value].areas,
      type: typeNames,
      order: ["ABCD", "BADC", "CDAB", "DCBA"],
    }[k];
    const el = document.createElement(options ? "select" : "input");
    el.dataset.k = k;
    el.setAttribute("aria-label", $("points").tHead.rows[0].cells[row.cells.length].textContent);
    if (options) options.forEach((v, i) => el.add(new Option(v, k === "fc" ? i + 1 : i)));
    else if (k === "key") el.maxLength = 24;
    else {
      el.type = "number";
      el.step = "any";
    }
    el.value = p[k] === null ? "" : (p[k] ?? 0);
    row.insertCell().append(el);
    if (k === "key") {
      row.insertCell().className = "reading";
      row.insertCell().className = "quality";
    }
  }
  const del = document.createElement("button");
  del.type = "button";
  del.textContent = "Xóa";
  del.onclick = () => {
    if (current.plc?.points.some(p => current.plc.devices[p.owner].name === $("deviceName").value.trim()
      && p.key === row.querySelector("[data-k=key]").value.trim()) && !confirm("Xóa điểm đọc đã lưu này?")) return;
    row.remove();
    dirty();
  };
  row.insertCell().append(del);
  function align() {
    const [, fc, , type, order, scale, bias, size] = row.querySelectorAll("[data-k]");
    type.disabled = order.disabled = +fc.value < 3;
    if (type.disabled) type.value = order.value = "0";
    const t = +type.value,
      string = t >= 13,
      bit = t === 8;
    size.disabled = !string && !bit;
    if (size.disabled) size.value = 0;
    if (string && +size.value === 0) size.value = 16;
    if (bit && +size.value > 15) size.value = 0;
    size.min = bit ? 0 : 1;
    size.max = bit ? 15 : t === 16 ? 248 : 250;
    size.step = t === 15 ? 2 : 1;
    size.title = bit ? "Bit 0 là bit thấp nhất" : "Số byte dữ liệu";
    scale.disabled = bias.disabled = string || t === 6 || t === 7;
    if (scale.disabled) {
      scale.value = 1;
      bias.value = 0;
    }
    const short = string || words({ type: t, fc: +fc.value }) === 1;
    if (short && +order.value > 1) order.value = 0;
    const labels =
      t >= 5 && t <= 7
        ? ["ABCDEFGH", "BADCFEHG", "GHEFCDAB", "HGFEDCBA"]
        : ["ABCD", "BADC", "CDAB", "DCBA"];
    labels.forEach((s, i) => {
      order.options[i].disabled = short && i > 1;
      order.options[i].text = short ? s.slice(0, 2) : s;
    });
  }
  row.onchange = () => {
    align();
    dirty();
  };
  align();
}
$("add").onclick = () => {
  if (readPlc().points.length >= maxPoints) return;
  const points = readRows(),
    last = points.at(-1);
  let i = points.length + 1;
  while (points.some((p) => p.key === "tag" + i)) i++;
  addPoint({
    key: "tag" + i,
    fc: last?.fc || 3,
    offset: last ? last.offset + words(last) : 0,
    type: last?.type || 0,
    order: last?.order || 0,
    size: last?.size || 0,
    scale: 1,
    bias: 0,
  });
  dirty();
  tbody.rows[tbody.rows.length - 1].querySelector("input").select();
};
function loadPlc(device = 0) {
  const c = current.plc || defaults;
  for (const k of [...plcNumbers, ...plcStrings]) $(k).value = c[k];
  $("mqttPass").value = $("token").value = "";
  $("clearPassword").value = 0;
  $("mqttPass").placeholder = c.hasPassword ? "Đã lưu" : "Tùy chọn";
  $("token").placeholder = c.hasToken ? "Đã lưu · Để trống để giữ" : "Đặt khóa riêng";
  drafts = c.devices.map((d, i) => ({
    ...d,
    points: c.points
      .filter((p) => p.owner === i)
      .map((p) => Object.fromEntries(pointFields.map((k) => [k, p[k]]))),
  }));
  selectDevice(drafts.length ? (drafts[device] ? device : 0) : -1);
  basePlc = JSON.stringify(readPlc());
  baseRevision = current.scanRevision ?? 0;
}
