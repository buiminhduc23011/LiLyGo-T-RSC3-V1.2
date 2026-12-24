function setNavCount(k, val) {
  const el = $("nb-" + k);
  if (!el) return;
  el.hidden = !val;
  if (val) el.textContent = val;
}
function displayPlc(c) {
  const active = drafts[selected];
  const vList = $("deviceVisualList");
  vList.replaceChildren();
  drafts.forEach((d, i) => {
    const link = busIndex(d.source) < 0 ? "TCP " + (d.host || "…") + ":" + d.port : names[busIndex(d.source)];
    const idText = fixedUnit(d.source) ? "" : (d.source === 14 ? " · DB" : " · ID ") + d.unit;
    const label = (d.name || "Chưa đặt tên") + " · " + link + idText + " · " + d.points.length + " điểm";
    const option = $("deviceList").options[i];
    if (option && option.text !== label) option.text = label;

    const item = document.createElement("button");
    item.type = "button";
    item.className = "dev-item" + (i === selected ? " active" : "");
    const left = document.createElement("strong");
    left.textContent = d.name || "Thiết bị " + (i + 1);
    const right = document.createElement("small");
    right.textContent = profiles[d.source].name + idText + " · " + d.points.length + "đ";
    item.append(left, right);
    item.onclick = () => {
      if (i === selected) return;
      captureDevice();
      selectDevice(i);
      dirty();
    };
    vList.append(item);
  });

  const serial = active && busIndex(active.source) >= 0;
  if (active) {
    $("unitField").hidden = fixedUnit(active.source);
    $("unitLabel").textContent = active.source === 14 ? "Số DB" : "Unit ID";
    $("addressHint").textContent = profiles[active.source].hint;
  }
  $("hostField").hidden = $("portField").hidden = !!serial;
  $("assignBus").hidden = !serial || +$("mode" + (busIndex(active.source))).value === 3;
  if (serial) $("assignBus").textContent = "Chuyển " + names[busIndex(active.source)] + " sang đọc RTU (tắt cầu nối TCP)";
  $("plcHint").textContent = serial
    ? names[busIndex(active.source)] +
      " · " +
      ($("assignBus").hidden ? "Đã chọn đọc RTU. " : "Chưa chọn đọc RTU. ") +
      "Dùng chung baud, parity và bit dừng trong Cổng nối tiếp."
    : active ? "Nhập IPv4 và cổng TCP của thiết bị (gợi ý " + profiles[active.source].port + ")." : "";
  $("localCount").textContent = active ? "(" + active.name + " · " + active.points.length + " điểm)" : "";
  const total = c.points.reduce((sum, p) => sum + words(p), 0);
  $("count").textContent =
    drafts.length + "/16 thiết bị · " + c.points.length + "/128 điểm · " + total + "/2.048 thanh ghi";
  setNavCount("plc", drafts.length ? drafts.length + " TB" : "");
  const outCount = (c.mqtt ? 1 : 0) + (c.socketio ? 1 : 0) + (c.opc ? 1 : 0);
  const count = outCount + +$("httpPush").value + +$("apiRead").value;
  setNavCount("outputs", count ? count + "/5" : "");

  $("blocks").textContent = online && current.plc?.enabled && current.reading?.message?.cycle
    ? "· Lượt #" + current.reading.message.cycle + " · " + (current.reading.requests ?? 0) + " yêu cầu" : "";
  $("add").disabled = c.points.length >= maxPoints;
  $("empty").hidden = !!active?.points.length;
  const r = current.reading,
    msg = r?.message;
  const running = current.plc;
  $("scanState").textContent = !online ? "Mất kết nối" : running?.enabled
    ? "Đang chạy · " + running.interval + " ms · Chờ TCP " + running.timeout + " ms"
    : "Đã dừng quét";
  const saved = new Map();
  for (const p of running?.points || []) {
    const d = running.devices[p.owner];
    saved.set(d.name + "." + p.key, { d, p });
  }
  const data = Object.create(null);
  let index = 0;
  for (const p of c.points) {
    const d = c.devices[p.owner], key = d.name + "." + p.key;
    const old = saved.get(key);
    const matches = old && ["name", "source", "unit", "host", "port"].every(k => old.d[k] === d[k])
      && pointFields.every(k => (k === "scale" || k === "bias") && p[k] != null
        ? Math.fround(old.p[k]) === Math.fround(p[k]) : old.p[k] === p[k]);
    const ready = matches && online && c.enabled && running.enabled && msg?.cycle;
    const value = ready ? msg[running.group]?.[key] ?? null : null;
    data[key] = value;
    if (p.owner !== selected) continue;
    const row = tbody.rows[index++];
    const state = !online ? "Mất kết nối" : !matches || c.enabled !== running.enabled ? "Chưa lưu"
      : !running.enabled ? "Đã dừng" : !ready ? "Chờ đọc" : value == null ? "Lỗi đọc" : "Tốt";
    const cell = row.querySelector(".reading"), quality = row.querySelector(".quality");
    const text = state === "Tốt" ? String(value) : "—";
    if (cell.textContent !== text) cell.textContent = text;
    if (quality.textContent !== state) {
      quality.textContent = state;
      quality.className = "quality " + (state === "Tốt" ? "st-ok" : !online || state === "Lỗi đọc" ? "st-bad" : "st-wait");
    }
  }
  $("preview").textContent = JSON.stringify(
    c.format === 2
      ? data
      : c.format === 1
        ? { [c.group]: data }
        : { device: c.device, cycle: msg?.cycle || 0, uptime_ms: msg?.uptime_ms || 0, [c.group]: data },
    null,
    2,
  );
  $("nodeHint").textContent =
    "OPC UA · opc.tcp://<IP máy tính>:" + c.opc_port + "/dbi/ · " + c.device + ".<thiết bị>.<tên trường>";
  $("cycle").textContent = "Chu kỳ #" + (msg?.cycle || 0);
  const mqttOn = !!current.plc?.mqtt;
  $("mqttState").textContent = !mqttOn
    ? "Đang tắt"
    : (r?.connected ? "Đã kết nối" : "Chưa kết nối") +
      " · " +
      (r?.published || 0) +
      " gửi · " +
      (r?.failures || 0) +
      " lỗi";
  $("mqttState").className = "pill " + (!mqttOn ? "" : r?.connected ? "ok" : "wait");
  $("summary").textContent =
    (current.plc?.enabled ? current.plc.devices.length + " thiết bị đang quét" : "Dừng đọc") +
    " · " +
    (current.plc?.points.length || 0) +
    " điểm đọc · MQTT: " +
    $("mqttState").textContent;

}
