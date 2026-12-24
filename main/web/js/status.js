function render(d) {
  const now = performance.now(),
    first = !current;
  if (first) boardView(d.hardware,d.cpuModel);
  if (d.hardware && online && current?.hardware && d.uptime < current.uptime) {
    ioDirty = false;
    buildIO(d.hardware);
  }
  if (d.hardware?.ethernet)
    $("ethernet").textContent = "LAN W5500 · DHCP · " + (d.ethernetIp || (d.hardware.started ? "Chờ IP" : "Lỗi khởi tạo")) +
      " · Wi-Fi " + (d.wifiIp || "chưa kết nối");
  if (!online) log("Đã kết nối với " + d.hostname);
  if (current && current.ip !== d.ip) log(d.ip ? "IP LAN mới " + d.ip : "Mất IP LAN");
  const direct = d.network.mode === 2;
  $("actual").textContent = d.ip
    ? "LAN · " + d.ip + " · Mask " + d.mask + " · GW " + d.gateway
    : direct
      ? "Điểm phát độc lập · 192.168.4.1"
      : "Chưa có IP LAN";
  $("radio").textContent = "MAC · " + (d.mac || "—") + (d.channel ? " · Kênh " + d.channel : "");
  $("host").textContent = d.hostname;
  $("railHost").textContent = d.hostname;
  const fw = d.firmware;
  $("fwBrand").textContent = fw ? "FW " + fw.version : "FW —";
  $("fwCurrent").textContent = fw ? "Đang chạy v" + fw.version : "Chưa hỗ trợ OTA";
  $("fwSlot").textContent = fw ? d.hostname + " · Vùng " + (fw.slot === "ota_0" ? "A" : "B") : "";
  $("fwLimit").textContent = fw?.maxSize ? "Tối đa " + (fw.maxSize / 1024).toLocaleString("vi-VN") + " KiB" : "";
  $("fwDrop").disabled = !fw?.maxSize;
  tag(
    "state",
    direct ? "Độc lập" : d.ip ? "Đã kết nối" : d.ap ? "Đang phát AP" : "Đang tìm mạng",
    direct || d.ip ? "ok" : "wait",
  );
  $("net").textContent = d.ethernetIp ? "Ethernet · " + d.ethernetIp : direct
    ? "DBI.Gateway · TCP qua điểm phát"
    : d.ip
      ? (d.network.mode === 1 ? "IP tĩnh" : "DHCP") +
        " · " +
        d.ssid +
        (d.ap && !d.network.keepAp ? " · Ghi lại IP LAN trước khi AP tắt" : " · " + (d.hardware?.name || "T-RSC3 V1.2"))
      : d.ssid
        ? "Đang kết nối " + d.ssid
        : "Chưa cấu hình mạng Wi-Fi 2,4 GHz";
  $("ap").textContent = d.ap ? "Đang phát DBI.Gateway" : "Đang tắt";
  $("ap").className = "pill " + (d.ap ? "ok" : "");
  $("ipLabel").textContent = d.ip ? "Địa chỉ LAN" : "IP điểm phát";
  $("ip").textContent = d.ip || (d.ap ? "192.168.4.1" : "—");
  $("railIp").textContent = d.ip || (d.ap ? "192.168.4.1" : "Chờ IP");
  $("signal").textContent = d.rssi == null ? "—" : d.rssi + " dBm";
  setNavCount("wifi", direct ? "AP" : d.ip ? "LAN" : "");
  const hasLoad = Number.isFinite(d.cpuLoad);
  const cpuStr = hasLoad
    ? d.cpuLoad.toLocaleString("vi-VN", { minimumFractionDigits: 1, maximumFractionDigits: 1 }) + "%"
    : "—";
  $("cpuLoad").textContent = cpuStr;
  $("topCpu").textContent = cpuStr;
  $("cpuBar").hidden = !hasLoad;
  if (hasLoad) $("cpuBar").value = d.cpuLoad;
  $("cpuModel").textContent = d.cpuModel ? d.cpuModel + " · " + d.cpuCores + " lõi" : "—";
  $("cpuMHz").textContent = d.cpuMHz ? d.cpuMHz + " MHz" : "—";
  const heapStr = Number.isFinite(d.heap) ? Math.round(d.heap / 1024) + " KiB" : "—";
  $("heap").textContent = heapStr;
  $("topHeap").textContent = heapStr;
  $("uptime").textContent = Math.floor(d.uptime / 3600) + "h " + Math.floor((d.uptime / 60) % 60) + "m";
  d.ports.forEach((p, i) => {
    const old = current?.ports[i];
    const state =
      p.mode === 3
        ? "Đọc RTU"
        : p.active
          ? "Có máy khách"
          : p.ready
            ? "Đang nghe"
            : p.mode
              ? direct || d.ip
                ? "Chưa mở"
                : "Chờ Wi-Fi"
              : "Đã tắt";
    if (old && (old.peer !== p.peer || old.ready !== p.ready))
      log(names[i] + " · " + state + (p.peer ? " " + p.peer : ""));
    if (old && p.errors > old.errors) log(names[i] + " · Thêm " + (p.errors - old.errors) + " lỗi");
    tag("link" + i, state, p.ready || p.mode === 3 ? "ok" : p.mode ? "wait" : "");
    $("desc" + i).textContent =
      modes[p.mode] +
      (p.mode === 3 ? "" : " · TCP " + p.port) +
      " · " +
      p.baud +
      " " +
      p.bits +
      "NEO"[p.parity] +
      p.stop;
    for (const k of ["rx", "tx", "errors"]) $(k + i).textContent = p[k].toLocaleString("vi-VN");
    $("errors" + i).className = p.errors ? "bad" : "";
    $("peer" + i).textContent = p.mode === 3 ? "Bộ quét nội bộ" : p.peer || "Chưa kết nối";
    $("diag" + i).textContent = p.timeouts + " / " + p.rejected;
    $("pol" + i).textContent =
      p.mode === 3
        ? "Chỉ đọc RTU"
        : p.mode === 2
          ? (p.readonly ? "Chỉ đọc" : "Đọc/Ghi") + " · ID " + p.first + "–" + p.last
          : p.mode === 1
            ? "Idle " + p.idle + "s"
            : "Cổng đóng";
    $("detail" + i).textContent =
      p.mode === 3
        ? "Quét RTU nội bộ · Hết giờ " + p.timeouts
        : "Máy khách " +
          (p.peer || "—") +
          (p.mode === 2
            ? " · Hết giờ " + p.timeouts + " · Bị chặn " + p.rejected + (p.readonly ? " · Chỉ đọc" : "")
            : " · Ngắt sau " + p.idle + " s rỗi");
    plot(i, p, old, now);
  });
  previousTime = now;
  current = d;
  online = true;
  if (d.hardware?.channels.length) refreshIO(d.hardware);
  $("live").textContent = "Trực tuyến";
  $("live").className = "dot";
  $("controls").disabled = false;
  if (first || applied) {
    let device = applied ? selected : 0;
    if (first) {
      try {
        const name = sessionStorage.getItem("resumeModbus");
        sessionStorage.removeItem("resumeModbus");
        if (name) {
          device = current.plc?.devices.findIndex(d => d.name === name) ?? -1;
          show("plc");
        }
      } catch { /* Storage may be disabled. */ }
    }
    const scroll = $("points").parentElement;
    const top = scroll.scrollTop, left = scroll.scrollLeft;
    restore(device);
    if (applied && drafts[device]) {
      scroll.scrollTop = top;
      scroll.scrollLeft = left;
    }
    applied = false;
    $("undo").disabled = false;
    $("save").disabled = false;
  } else dirty();
}
let nextPoll, applied = false, pollId = 0;
function schedule() {
  clearTimeout(nextPoll);
  const watching = online && current?.plc?.enabled && !$("plc").hidden && !document.hidden;
  const interval = !$("io").hidden && !document.hidden ? 1000 : watching ? Math.min(current.plc.interval, 3000) : 3000;
  nextPoll = setTimeout(poll, watching && !current.reading?.message?.cycle ? Math.min(400, interval) : interval);
}
document.addEventListener("visibilitychange", () => {
  if (!document.hidden && current && !saving) {
    clearTimeout(nextPoll);
    poll();
  }
});
async function poll() {
  if (saving || ioBusy) return;
  const id = ++pollId;
  const controller = new AbortController(),
    timeout = setTimeout(() => controller.abort(), 5500);
  try {
    const res = await fetch("/status", { cache: "no-store", signal: controller.signal });
    if (saving || id !== pollId) return;
    if (res.status === 401) {
      location.replace("/");
      return;
    }
    if (!res.ok) throw Error();
    const data = await res.json();
    if (!saving && id === pollId) render(data);
  } catch {
    if (!saving && id === pollId) {
      if (online) log("Mất liên lạc với gateway");
      online = false;
      $("live").textContent = "Mất kết nối";
      $("live").className = "dot bad";
      tag("state", "Mất liên lạc", "wait");
      dirty();
    }
  } finally {
    clearTimeout(timeout);
    if (!saving && id === pollId) schedule();
  }
}
const post = (url, data, signal) =>
  fetch(url, {
    signal,
    method: "POST",
    headers: { "X-RSC3": "1", "Content-Type": "application/json" },
    body: JSON.stringify(data),
  });
