const $ = (id) => document.getElementById(id);
const icons = {
  plc: "M3 4h18v16H3zM3 9h18M3 14h18M9 4v16",
  outputs: "M3 12h17m-6-6 6 6-6 6M3 6h4M3 18h4",
  overview: "M3 3h7v7H3zM14 3h7v7h-7zM3 14h7v7H3zM14 14h7v7h-7z",
  serial: "M4 5h16l2 3-3 11H5L2 8zM6 10h1m4 0h1m4 0h1m-9 4h1m4 0h1",
  wifi: "M2 8q10-9 20 0M5 12q7-6 14 0M8 16q4-3 8 0M12 20h.1",
  firmware: "M4 15v5h16v-5M12 16V3M7 8l5-5 5 5",
  profiles: "M3 6h7l2 2h9v12H3zM6 3h6l2 2h5",
  exit: "M10 4H4v16h6m-1-8h12m-5-5 5 5-5 5",
  tune: "M3 7h4m4 0h10M3 17h10m4 0h4M7 5h4v4H7zM13 15h4v4h-4z",
  clock: "M22 12a10 10 0 1 1-20 0 10 10 0 1 1 20 0M12 6v6l4 2",
  io: "M3 6h18M3 18h18M8 3v6M16 15v6",
  lan: "M8 3h8v6H8zM3 16h6v5H3zM15 16h6v5h-6zM12 9v4M6 16v-3h12v3",
  down: "M12 3v12m-5-5 5 5 5-5M4 16v5h16v-5",
  up: "M12 16V4m-5 5 5-5 5 5M4 16v5h16v-5",
  save: "M4 4h13l3 3v13H4zM8 4v6h8V4M8 20v-6h8v6",
};
function icon(k) {
  return `<svg class="icon" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d="${icons[k]}"/></svg>`;
}
const tabs = {
  overview: "Tổng quan",
  plc: "Thiết bị",
  outputs: "Truyền dữ liệu",
  io: "Ngõ vào / ra",
  serial: "Cổng nối tiếp",
  wifi: "Mạng Wi-Fi",
  profiles: "Sao lưu",
  firmware: "Firmware",
};
const subtitles = {
  overview: "Trạng thái phần cứng, cổng nối tiếp và nhật ký phiên",
  plc: "Quản lý PLC và thiết bị Modbus, ánh xạ thanh ghi và giám sát trực tiếp",
  outputs: "JSON, HTTP / Webhook, API đọc, MQTT, Socket.IO và OPC UA",
  io: "Theo dõi tín hiệu số, đặt tên kênh và điều khiển ngõ ra",
  serial: "Thông số khung UART, TCP Server và bộ lọc Modbus RTU",
  wifi: "Kết nối mạng 2,4 GHz, định tuyến IPv4 tĩnh và AP dự phòng",
  firmware: "Cập nhật phiên bản qua mạng nội bộ",
  profiles: "Xuất/nhập cấu hình cổng nối tiếp hoặc đặt lại mặc định",
};

$("wifiEye").onclick = () => {
  const p = $("password");
  p.type = p.type === "password" ? "text" : "password";
};

$("copyJson").onclick = async () => {
  try {
    await navigator.clipboard.writeText($("preview").textContent);
    say("Đã sao chép JSON.", 2200);
  } catch {
    say("Không thể sao chép tự động trên kết nối HTTP.", 2600);
  }
};

const names = ["RS232", "RS485"],
  modes = ["Tắt", "TCP ↔ Serial", "Modbus TCP ↔ RTU", "Thiết bị · Đọc RTU"];
const fields = {
  mode: ["Chế độ", modes],
  port: ["Cổng TCP", 1, 65535],
  baud: ["Baud", [1200, 2400, 4800, 9600, 19200, 38400, 57600, 115200]],
  bits: ["Bit dữ liệu", [7, 8]],
  parity: ["Parity", ["Không", "Chẵn", "Lẻ"]],
  stop: ["Bit dừng", [1, 2]],
  idle: ["Ngắt TCP khi rỗi (giây)", 10, 3600],
  response: ["Chờ phản hồi RTU (ms)", 100, 5000],
  readonly: ["Quyền Modbus", ["Đọc và ghi", "Chỉ đọc"]],
  first: ["Unit ID từ", 1, 247],
  last: ["Đến Unit ID", 1, 247],
};
const keys = Object.keys(fields);
function field(k, i) {
  const [label, values, max] = fields[k],
    id = k + i;
  const input = max
    ? `<input id="${id}" type="number" required min="${values}" max="${max}" inputmode="numeric" placeholder="${values}–${max}">`
    : `<select id="${id}">${values.map((s, j) => `<option value="${typeof s === "number" ? s : j}">${s}</option>`).join("")}</select>`;
  return `<label class="${k === "idle" ? "full" : ""}">${label}${input}</label>`;
}
const navGroups = [
  ["Giám sát", ["overview"]],
  ["Thu thập & Đầu ra", ["plc", "io", "outputs"]],
  ["Hạ tầng & Hệ thống", ["serial", "wifi", "profiles", "firmware"]],
];
document.querySelector("nav").innerHTML = navGroups
  .map(
    ([g, list]) =>
      `<div class="nav-sec">${g}</div>` +
      list
        .map(
          (k) =>
            `<button type="button" data-go="${k}" data-icon="${k}"><span>${tabs[k]}</span><span class="nav-cnt" id="nb-${k}" hidden></span></button>`,
        )
        .join(""),
  )
  .join("");
