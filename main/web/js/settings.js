function restore(device = 0) {
  loadHttp();
  loadPlc(device);
  $("networkMode").value = current.network.mode;
  $("keepAp").value = current.network.keepAp;
  for (const k of ipKeys) $(k).value = current.network[k];
  syncNet();
  $("found").hidden = true;
  populate(current.ports);
  $("ssid").value = current.ssid;
  $("password").value = "";
  $("password").placeholder = current.ssid ? "Để trống để giữ mật khẩu" : "8–63 byte";
  dirty();
}
function readPorts() {
  return names.map((_, i) =>
    Object.fromEntries(keys.map((k) => [k, $(k + i).value === "" ? null : +$(k + i).value])),
  );
}
function scanMatches(actual, expected) {
  if (!actual || actual.devices.length !== expected.devices.length || actual.points.length !== expected.points.length)
    return false;
  return ["enabled", "interval", "timeout"].every(k => actual[k] === expected[k])
    && expected.devices.every((d, i) => Object.keys(d).every(k => actual.devices[i][k] === d[k]))
    && expected.points.every((p, i) => ["owner", ...pointFields].every(k =>
      k === "scale" || k === "bias" ? Math.fround(actual.points[i][k]) === Math.fround(p[k])
        : actual.points[i][k] === p[k]));
}

async function saveScan(scan) {
  if (!validatePlc(scan, current.ports, true)) return;
  if (baseRevision !== (current.scanRevision ?? 0))
    return say("Cấu hình trên bo đã thay đổi. Tải lại trang trước khi lưu.");
  saving = true;
  ++pollId;
  clearTimeout(nextPoll);
  $("controls").disabled = $("save").disabled = $("undo").disabled = true;
  $("scanState").textContent = "Đang áp dụng…";
  try {
    const res = await post("/modbus", { revision: baseRevision, ...compact(scan) });
    if (res.status === 401) return location.replace("/");
    if (!res.ok) throw Error();
    const reply = await res.text();
    if (reply !== "APPLIED" && reply !== "UNCHANGED") throw Error();
    saving = false;
    await poll();
    if (!online || !scanMatches(current.plc, scan)) throw Error();
    baseRevision = current.scanRevision ?? 0;
    basePlc = JSON.stringify({ ...JSON.parse(basePlc), ...scan });
    say(scan.enabled ? "Đã lưu thiết bị · Chu kỳ " + scan.interval + " ms · Chờ TCP " + scan.timeout + " ms"
      : "Đã lưu. Đã dừng quét.", 2500);
  } catch {
    say("Chưa xác nhận được cấu hình thiết bị. Kiểm tra kết nối và thông số trên bo.");
  } finally {
    saving = false;
    $("controls").disabled = false;
    dirty();
    schedule();
  }
}
function systemChanged(ports) {
  const net = network();
  return Object.entries(net).some(([k, v]) => current.network[k] !== v) ||
    (net.mode !== 2 && ($("ssid").value !== current.ssid || $("password").value)) ||
    ports.some((p, i) => keys.some(k => p[k] !== current.ports[i][k]));
}
function dirty() {
  if (!current || !basePlc) return;
  const portsDraft = readPorts();
  const activePorts = portsDraft.filter((p) => p.mode > 0).length;
  setNavCount("serial", activePorts + "/" + (current.hardware?.serial.filter(Boolean).length ?? 2));
  const plc = readPlc();
  displayPlc(plc);
  const http = readHttp();
  displayHttp(http);
  $("bar").hidden = JSON.stringify(plc) === basePlc && !systemChanged(portsDraft) && JSON.stringify(http) === httpBase;
  $("save").disabled = !online || saving || applied;
  $("undo").disabled = saving || applied;
}
$("settings").oninput = dirty;
$("undo").onclick = () => restore(selected);

function check(ports) {
  if (!Array.isArray(ports) || ports.length !== 2) throw Error("Cần đủ hai cổng.");
  for (const [i, p] of ports.entries()) {
    const fail = (k, msg) => {
      throw Object.assign(Error(names[i] + " · " + msg), { field: k + i });
    };
    for (const [k, [label, values, max]] of Object.entries(fields)) {
      const v = p?.[k];
      if (
        !Number.isInteger(v) ||
        (max ? v < values || v > max : !values.some((s, j) => (typeof s === "number" ? s : j) === v))
      )
        fail(k, label + " không hợp lệ" + (max ? " (" + values + "–" + max + ")" : ""));
    }
    if (p.port === 80 || (i && p.port === ports[0].port && !current?.hardware?.serial.includes(null)))
      fail("port", "Hai cổng TCP phải khác nhau và khác 80.");
    if (p.mode >= 2 && p.bits !== 8) fail("bits", "Modbus cần 8 bit.");
    if (p.first > p.last) fail("first", "Khoảng Unit ID bị đảo.");
  }
}
function validated() {
  const ports = readPorts();
  try {
    check(ports);
    return ports;
  } catch (e) {
    show("serial");
    const input = $(e.field);
    if (input) {
      input.closest('[id^="rtu"]')?.removeAttribute("hidden");
      input.focus();
    }
    say(e.message);
  }
}
$("download").onclick = () => {
  const ports = validated();
  if (!ports) return;
  const a = document.createElement("a");
  a.href = URL.createObjectURL(
    new Blob([JSON.stringify({ schema: "rsc3-1", ports }, null, 2)], { type: "application/json" }),
  );
  a.download = "DBI-ports.json";
  a.click();
  setTimeout(() => URL.revokeObjectURL(a.href), 2000);
};
$("upload").onclick = () => $("file").click();
$("file").onchange = async (e) => {
  const file = e.target.files[0];
  if (!file) return;
  e.target.value = "";
  try {
    if (file.size > 8192) throw Error();
    const data = JSON.parse(await file.text());
    if (data?.schema !== "rsc3-1") throw Error();
    check(data.ports);
    if (current.hardware) data.ports.forEach((p,i) => { if (!current.hardware.serial[i]) p.mode = 0; });
    populate(data.ports);
    dirty();
    show("serial");
    say("Đã nhập vào biểu mẫu. Kiểm tra trước khi lưu.");
  } catch (err) {
    say(err.field ? err.message : "Tệp không đúng định dạng DBI.Gateway hoặc vượt 8 KB.");
  }
};
$("reset").onclick = () => {
  populate(
    names.map((_, i) => ({
      mode: 0,
      port: 4001 + i,
      baud: 9600,
      bits: 8,
      parity: 0,
      stop: 1,
      idle: 120,
      response: 1000,
      readonly: 0,
      first: 1,
      last: 247,
    })),
  );
  dirty();
  show("serial");
};
