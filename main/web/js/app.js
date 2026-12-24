$("settings").onsubmit = async (e) => {
  e.preventDefault();
  if (saving || !online || $("bar").hidden) return;
  const plc = readPlc(), scan = scanFields(plc);
  const base = scanFields(JSON.parse(basePlc));
  const changed = JSON.stringify(scan) !== JSON.stringify(base);
  const http = readHttp(), httpChanged = JSON.stringify(http) !== httpBase;
  const scanOnly = !httpChanged && !systemChanged(readPorts()) && JSON.stringify({ ...plc, ...base }) === basePlc;
  const needsPort = scan.enabled && scan.devices.some(d => {
    if (busIndex(d.source) < 0) return false;
    const port = current.ports[busIndex(d.source)];
    return port.mode !== 3 || d.unit < port.first || d.unit > port.last;
  });
  if (changed && (scanOnly || (!$("plc").hidden && !needsPort))) return saveScan(scan);
  if (httpChanged) {
    if (!validateHttp(http)) return;
    // Save web delivery independently of drafts on other pages.
    if ((!$("outputs").hidden && JSON.stringify({ ...plc, ...base }) === basePlc) ||
        (JSON.stringify(plc) === basePlc && !systemChanged(readPorts()))) {
      saving = true;
      ++pollId;
      $("controls").disabled = $("save").disabled = $("undo").disabled = true;
      try {
        await applyHttp(http);
        say("Đã áp dụng HTTP và API đọc.", 2200);
      } catch {
        say("Không lưu được HTTP/API. Kiểm tra cấu hình và kết nối.");
      } finally {
        saving = false;
        $("controls").disabled = false;
        dirty();
        schedule();
      }
      return;
    }
  }
  const net = network(),
    ssid = net.mode === 2 ? current.ssid : $("ssid").value,
    password = net.mode === 2 ? "" : $("password").value;
  if (!validateNetwork(net, ssid)) return;
  const len = (s) => new TextEncoder().encode(s).length;
  if (
    len(ssid) > 32 ||
    len(password) > 63 ||
    (password && (!ssid || len(password) < 8)) ||
    (ssid && ssid !== current.ssid && !password)
  ) {
    show("wifi");
    say("SSID tối đa 32 byte. Mạng mới cần mật khẩu 8–63 byte.");
    return;
  }
  const ports = validated();
  if (!ports) return;
  if (!validatePlc(plc, ports)) return;
  if (
    !confirm(
      (!ssid && current.ssid ? "Quên mạng Wi-Fi đã lưu. " : "") +
        "Lưu cấu hình? Thay đổi mạng, cổng hoặc đầu ra có thể làm gateway khởi động lại và ngắt kết nối.",
    )
  )
    return;
  saving = true;
  $("controls").disabled = $("save").disabled = $("undo").disabled = true;
  ++pollId;
  let webSaved = false;
  try {
    if (httpChanged) {
      await applyHttp(http);
      webSaved = true;
    }
    const res = await post("/save", { ssid, password, ports, network: net, plc: compact(plc) });
    if (res.status === 401) {
      location.replace("/");
      return;
    }
    if (!res.ok) throw Error();
    $("password").value = "";
    if ((await res.text()) === "APPLIED") {
      applied = true;
      saving = false;
      say(plc.enabled ? "Đã lưu và áp dụng cấu hình." : "Đã lưu. Đã dừng quét.", 1800);
      clearTimeout(nextPoll);
      await poll();
      return;
    }
    if (!$("plc").hidden && drafts[selected]) {
      try {
        sessionStorage.setItem("resumeModbus", drafts[selected].name);
      } catch { /* Saving works even without browser storage. */ }
    }
    say(
      net.mode === 1
        ? "Đã lưu. Sau khi khởi động lại, mở http://" + net.address + "/ trên LAN."
        : "Đã lưu. Đang khởi động lại. Nếu đổi mạng, kết nối lại DBI.Gateway.",
      0,
    );
    setTimeout(() => location.reload(), 7500);
  } catch {
    saving = false;
    $("controls").disabled = $("undo").disabled = false;
    dirty();
    say(webSaved ? "Đã lưu HTTP/API. Chưa xác nhận được các thay đổi khác."
      : "Chưa xác nhận được cấu hình. Kiểm tra kết nối và tải lại trang.");
    schedule();
  }
};
poll();
