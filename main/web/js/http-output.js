const httpFields = { push: "httpPush", method: "httpMethod", auth: "httpAuth",
  period: "httpPeriod", timeout: "httpTimeout", api: "apiRead" };
const httpDefaults = { push: 0, method: 0, auth: 0, period: 0, timeout: 3000, api: 0, url: "" };
let httpBase;
function readHttp() {
  const h = {};
  for (const [key, id] of Object.entries(httpFields))
    h[key] = $(id).value === "" ? null : +$(id).value;
  return { ...h, url: $("httpUrl").value.trim(),
    secret: h.auth ? $("httpSecret").value : "", key: h.api ? $("apiKey").value : "" };
}
function loadHttp() {
  const h = current.httpOutput || httpDefaults;
  for (const [key, id] of Object.entries(httpFields)) $(id).value = h[key];
  $("httpUrl").value = h.url;
  $("httpSecret").value = $("apiKey").value = "";
  $("apiKey").type = "password";
  $("showApiKey").textContent = "Hiện khóa";
  $("apiKey").placeholder = h.hasKey ? "Đã lưu · Để trống để giữ" : "Nhập hoặc tạo khóa";
  httpBase = JSON.stringify(readHttp());
}
$("newApiKey").onclick = () => {
  $("apiRead").value = "1";
  $("apiKey").value = Array.from(crypto.getRandomValues(new Uint8Array(24)),
    b => b.toString(16).padStart(2, "0")).join("");
  $("apiKey").type = "text";
  $("showApiKey").textContent = "Ẩn khóa";
  dirty();
  $("apiKey").select();
};
$("showApiKey").onclick = () => {
  const show = $("apiKey").type === "password";
  $("apiKey").type = show ? "text" : "password";
  $("showApiKey").textContent = show ? "Ẩn khóa" : "Hiện khóa";
};
function keepsSecret(h) {
  const old = current.httpOutput;
  return old?.hasSecret && old.url === h.url && old.auth === h.auth;
}
function displayHttp(h) {
  const live = current.httpOutput || httpDefaults;
  $("secretField").hidden = !h.auth;
  $("apiKey").disabled = $("showApiKey").disabled = !h.api;
  $("httpSecret").placeholder = keepsSecret(h) ? "Đã lưu · Để trống để giữ" : "Nhập khóa cho đích này";
  $("apiExample").textContent = "GET " + location.origin + "/api/data\nX-API-Key: <khóa đọc>";
  $("httpExample").textContent = ["POST","PUT","PATCH"][h.method] + " " + (h.url || "<URL nhận>") +
    "\nContent-Type: application/json" + ["", "\nAuthorization: Bearer <token>", "\nX-API-Key: <khóa>"][h.auth];
  const ok = live.code >= 200 && live.code < 300;
  const errors = { "-1": "Lỗi kết nối", "-2": "Chờ NTP", "-3": "Thiếu TLS", "-4": "Thiếu bộ nhớ" };
  tag("httpState", !online ? "Mất kết nối" : !live.push ? "Đang tắt" : !current.plc?.enabled ? "Dừng quét" :
    live.busy ? "Đang gửi" : live.code > 0 ? "HTTP " + live.code : errors[live.code] || "Chờ mẫu",
    live.push && online ? (ok ? "ok" : "wait") : "");
  tag("apiState", !online ? "Mất kết nối" : !live.api ? "Đang tắt" :
    current.reading?.message?.cycle ? "Đang bật" : "Chờ mẫu", live.api && online ? "ok" : "");
  $("httpMetrics").textContent = (live.sent || 0) + " đã gửi · " + (live.failed || 0) +
    " lỗi · " + (live.skipped || 0) + " bỏ qua";
  $("httpHint").textContent = live.push && !current.plc?.enabled ? "Bật quét thiết bị để gửi dữ liệu." : !live.push ? "Bật và bấm Lưu để gửi từ lượt quét tiếp theo." :
    live.code === -2 ? "Kiểm tra DNS và kết nối tới pool.ntp.org." :
    live.code === -1 ? "Kiểm tra URL, mạng và chứng chỉ HTTPS." :
    "Chỉ phản hồi 2xx được tính là thành công. Bo không theo chuyển hướng.";
}
function validateHttp(h) {
  const fail = (id, msg) => { show("outputs"); $(id).focus(); say(msg); return false; };
  if (h.push || h.url) {
    try {
      const u = new URL(h.url);
      if (!/^https?:\/\/[^/:?]/.test(h.url) || !/^[!-~]+$/.test(h.url) || /[@#\\]/.test(h.url) ||
          !u.hostname || u.port === "0") throw Error();
    } catch { return fail("httpUrl", "Nhập URL http:// hoặc https:// hợp lệ, không chèn tài khoản hoặc khóa."); }
  }
  if (!Number.isInteger(h.period) || h.period < 0 || h.period > 3600000)
    return fail("httpPeriod", "Khoảng gửi từ 0 đến 3.600.000 ms.");
  if (!Number.isInteger(h.timeout) || h.timeout < 250 || h.timeout > 30000)
    return fail("httpTimeout", "Thời gian chờ từ 250 đến 30.000 ms.");
  if ((h.push && h.auth && !h.secret && !keepsSecret(h)) || (h.secret && !/^[!-~]+$/.test(h.secret)))
    return fail("httpSecret", "Nhập token hoặc API key, không có khoảng trắng. Đổi URL cần nhập lại khóa.");
  if (h.api && (h.key ? !/^[!-~]{16,64}$/.test(h.key) : !current.httpOutput?.hasKey))
    return fail("apiKey", "Nhập hoặc tạo khóa đọc riêng 16–64 ký tự ASCII, không có khoảng trắng.");
  return true;
}
async function applyHttp(h) {
  const r = await post("/http-output", h);
  if (r.status === 401) location.replace("/");
  if (!r.ok) throw Error();
  current.httpOutput = await r.json();
  loadHttp();
}
