function validatePlc(c, ports, scanOnly = false) {
  const valid = (s) => /^[A-Za-z0-9_.-]+$/.test(s),
    range = (v, min, max) => Number.isInteger(v) && v >= min && v <= max;
  const fail = (msg, k = "plc") => {
    show(k);
    say(msg);
    return false;
  };
  if (!range(c.timeout, 100, 5000) || !range(c.interval, 250, 3600000))
    return fail("Chu kỳ 250–3.600.000 ms, chờ TCP 100–5.000 ms.");
  if (c.enabled && !drafts.length) return fail("Thêm ít nhất một thiết bị.");
  const deviceError = (i, msg) => {
    selectDevice(i);
    dirty();
    return fail((drafts[i].name || "Thiết bị " + (i + 1)) + " · " + msg);
  };
  for (const [i, d] of drafts.entries()) {
    if (!/^[A-Za-z0-9_-]{1,16}$/.test(d.name) || drafts.slice(0, i).some((x) => x.name === d.name))
      return deviceError(i, "Tên phải duy nhất, dùng chữ không dấu, số, gạch ngang hoặc gạch dưới.");
    if (busIndex(d.source)>=0 && current.hardware && !current.hardware.serial[busIndex(d.source)])
      return deviceError(i, "Bo không có cổng này. Chọn giao tiếp khác hoặc xóa thiết bị.");
    if (!range(d.unit, 1, 247)) return deviceError(i, d.source === 14 ? "Số DB từ 1 đến 247." : "Unit ID từ 1 đến 247.");
    if (busIndex(d.source) < 0) {
      const ip = ipNumber(d.host);
      if (!(ip >= 16777216 && ip < 0xe0000000 && ip >>> 24 !== 127) || !range(d.port, 1, 65535))
        return deviceError(i, "Kiểm tra IPv4 và cổng TCP.");
    } else if (c.enabled) {
      const port = ports[busIndex(d.source)];
      if (port.mode !== 3 || d.unit < port.first || d.unit > port.last)
        return fail(
          d.name + " · Kiểm tra chế độ Thiết bị · Đọc RTU và khoảng Unit ID trên " + names[busIndex(d.source)],
          "serial",
        );
    }
    if (
      drafts
        .slice(0, i)
        .some(
          (x) =>
            transport(x.source) === transport(d.source) &&
            x.unit === d.unit &&
            (busIndex(d.source) >= 0 || (x.host === d.host && x.port === d.port)),
        )
    )
      return deviceError(i, fixedUnit(d.source) ? "Trùng địa chỉ PLC và cổng TCP." : d.source === 14 ? "Trùng số DB trên cùng PLC." : "Trùng Unit ID trên cùng kết nối.");
    if (!d.points.length) return deviceError(i, "Thêm ít nhất một điểm đọc.");
  }
  if (c.points.length > maxPoints || c.points.reduce((sum, p) => sum + words(p), 0) > maxWords)
    return fail("Vượt 128 điểm hoặc 2.048 thanh ghi.");
  for (const [owner, d] of drafts.entries()) {
    const seen = new Set();
    for (const [i, p] of d.points.entries()) {
      if (
        (p.type === 8 && !range(p.size, 0, 15)) ||
        (p.type >= 13 &&
          (!range(p.size, 1, p.type === 16 ? 248 : 250) || (p.type === 15 && p.size % 2)))
      )
        return deviceError(
          owner,
          "Dòng " + (i + 1) + " sai độ dài byte hoặc vị trí bit. UTF-16 cần số byte chẵn.",
        );
      if (
        !valid(p.key) ||
        seen.has(p.key) ||
        !addressOK(d.source, p) ||
        ![p.scale, p.bias].every((v) => Number.isFinite(v) && Number.isFinite(Math.fround(v)))
      )
        return deviceError(
          owner,
          "Dòng " +
            (i + 1) +
            " sai tên, trùng trường, vượt vùng nhớ hoặc thông số không hợp lệ. Tên dùng chữ không dấu, số, dấu chấm, gạch ngang, gạch dưới.",
        );
      seen.add(p.key);
    }
  }
  if (scanOnly) return true;
  if (!valid(c.device) || !valid(c.group) || ["device", "cycle", "uptime_ms"].includes(c.group))
    return fail("Kiểm tra mã thiết bị và tên nhóm JSON.", "outputs");
  if (
    !range(c.broker_port, 1, 65535) ||
    !range(c.opc_port, 1, 65535) ||
    (c.mqtt && (!valid(c.broker) || !c.topic || /[+#]/.test(c.topic)))
  )
    return fail("Kiểm tra broker, topic và cổng đích.", "outputs");
  if (c.socketio && (!valid(c.event) || !/^https?:\/\/[^\s/]+/.test(c.socket_url)))
    return fail("Kiểm tra URL và sự kiện Socket.IO.", "outputs");
  if (
    (c.socketio || c.opc) &&
    (c.token ? c.token.length < 16 || !valid(c.token) : !current.plc?.hasToken)
  )
    return fail(
      "Cần khóa đọc 16–64 ký tự ASCII gồm chữ, số, dấu chấm, gạch ngang hoặc gạch dưới.",
      "outputs",
    );
  return true;
}
