
document
  .querySelectorAll("[data-icon]")
  .forEach((el) => el.insertAdjacentHTML("afterbegin", icon(el.dataset.icon)));

function show(k) {
  for (const name in tabs) $(name).hidden = k !== name;
  document.querySelectorAll("nav button").forEach((b) => {
    if (b.dataset.go === k) b.setAttribute("aria-current", "page");
    else b.removeAttribute("aria-current");
  });
  $("title").textContent = tabs[k];
  $("subtitle").textContent = subtitles[k] || "";
  window.scrollTo(0, 0);
}
document.querySelectorAll("[data-go]").forEach(b => {
  b.onclick = () => {
    show(b.dataset.go);
    if (current && !saving) schedule();
  };
});
show("overview");

let current,
  online = false,
  saving = false,
  timer,
  previousTime;
const samples = [[], []];

function say(s, ms = 4800) {
  clearTimeout(timer);
  $("notice").textContent = s;
  $("notice").hidden = false;
  if (ms) timer = setTimeout(() => ($("notice").hidden = true), ms);
}
$("notice").onclick = () => ($("notice").hidden = true);

document.addEventListener("keydown", (ev) => {
  if ((ev.ctrlKey || ev.metaKey) && ev.key.toLowerCase() === "s") {
    ev.preventDefault();
    if (!$("bar").hidden && !$("save").disabled) $("settings").requestSubmit();
  } else if (ev.key === "Escape") {
    const bulk = document.querySelector(".bulk");
    if (bulk?.open) bulk.open = false;
    if (!$("notice").hidden) $("notice").hidden = true;
  }
});

function sync(i) {
  const mode = +$("mode" + i).value;
  for (const k of ["idle", "port", "readonly"]) $(k + i).parentElement.hidden = mode === 3;
  $("rtu" + i).hidden = mode < 2;
  $("bits" + i).disabled = mode >= 2;
  if (mode >= 2) $("bits" + i).value = 8;
  $("hint" + i).textContent = [
    "Cổng không mở kết nối. Cấu hình vẫn được lưu.",
    "Chuyển tiếp luồng byte hai chiều, không phân tích giao thức.",
    "Cầu nối Modbus TCP ↔ RTU có lọc Unit ID và quyền ghi.",
    "Cổng dành riêng cho bộ quét thiết bị Modbus RTU nội bộ (chỉ đọc).",
  ][mode];
}
function populate(ports) {
  ports.forEach((p, i) => {
    for (const k of keys) $(k + i).value = p[k];
    sync(i);
  });
}
