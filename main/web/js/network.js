const ipKeys = ["address", "mask", "gateway", "dns", "backup"];
function network() {
  const mode = +$("networkMode").value;
  return {
    mode,
    keepAp: mode === 2 ? 0 : +$("keepAp").value,
    ...Object.fromEntries(ipKeys.map((k) => [k, mode === 1 ? $(k).value.trim() : ""])),
  };
}
function syncNet() {
  const mode = +$("networkMode").value;
  for (const k of ["station", "keepLabel", "scan"]) $(k).hidden = mode === 2;
  $("direct").hidden = mode < 2;
  $("static").hidden = mode !== 1;
  if (mode === 1 && !$("mask").value) $("mask").value = current?.mask || "255.255.255.0";
}
$("networkMode").onchange = () => {
  syncNet();
  dirty();
};
function ipNumber(s) {
  const parts = s.split(".");
  if (parts.length !== 4 || parts.some((t) => !/^(0|[1-9][0-9]{0,2})$/.test(t) || +t > 255)) return NaN;
  return parts.reduce((n, t) => 256 * n + Number(t), 0);
}
function validateNetwork(n, ssid) {
  if (n.mode !== 1) return true;
  const fail = (k, msg) => {
    show("wifi");
    $(k).focus();
    say(msg);
    return false;
  };
  if (!ssid) return fail("ssid", "IP tĩnh cần tên mạng Wi-Fi.");
  const ip = ipNumber(n.address),
    mask = ipNumber(n.mask),
    host = ~mask >>> 0;
  const valid = (v) => Number.isFinite(v) && v >>> 24 > 0 && v >>> 24 !== 127 && v >>> 24 < 224;
  const usable = (v) => valid(v) && (v & host) !== 0 && (v & host) !== host;
  if (!mask || host < 3 || host & (host + 1))
    return fail("mask", "Mặt nạ mạng phải liên tục từ /1 đến /30.");
  if (!usable(ip)) return fail("address", "Cần địa chỉ IPv4 hợp lệ, khác địa chỉ mạng và broadcast.");
  if ((ip & mask) === (0xc0a80401 & mask) || ip >>> 8 === 0xc0a804)
    return fail("address", "Dải IP trùng mạng quản trị 192.168.4.0/24.");
  const gw = ipNumber(n.gateway);
  if (n.gateway && (!usable(gw) || gw === ip || (ip & mask) !== (gw & mask)))
    return fail("gateway", "Gateway phải là địa chỉ khác trong cùng mạng.");
  if (n.backup && !n.dns) return fail("dns", "Nhập DNS chính trước DNS phụ.");
  for (const k of ["dns", "backup"])
    if (n[k] && !valid(ipNumber(n[k]))) return fail(k, "Địa chỉ DNS không hợp lệ.");
  return true;
}
$("scan").onclick = async () => {
  const b = $("scan"),
    label = b.innerHTML;
  b.disabled = true;
  b.textContent = "Đang quét…";
  $("found").hidden = true;
  try {
    const r = await post("/scan", {});
    if (r.status === 401) {
      location.replace("/");
      return;
    }
    if (!r.ok) throw Error();
    const list = await r.json(),
      seen = new Set();
    $("results").replaceChildren(new Option("Chọn Wi-Fi 2,4 GHz", ""));
    for (const item of list) {
      let name;
      try {
        name = new TextDecoder("utf-8", { fatal: true }).decode(
          Uint8Array.from(item.hex.match(/../g), (x) => parseInt(x, 16)),
        );
      } catch {
        continue;
      }
      if (seen.has(name)) continue;
      if (item.supported) seen.add(name);
      const option = new Option(
        name +
          " · " +
          item.rssi +
          " dBm · Kênh " +
          item.channel +
          (item.supported ? "" : " · Không hỗ trợ"),
        name,
      );
      option.disabled = !item.supported;
      $("results").add(option);
    }
    $("found").hidden = !list.length;
    if (!seen.size) say("Không thấy mạng hỗ trợ. Có thể nhập SSID thủ công.");
  } catch {
    say("Wi-Fi đang bận hoặc mất kết nối. Vui lòng quét lại.");
  } finally {
    b.disabled = false;
    b.innerHTML = label;
  }
};
$("results").onchange = (e) => {
  if (e.target.value) {
    $("ssid").value = e.target.value;
    $("password").value = "";
    dirty();
    $("password").focus();
  }
};
