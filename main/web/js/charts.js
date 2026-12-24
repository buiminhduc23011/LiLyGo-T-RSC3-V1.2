function log(s) {
  const row = document.createElement("div"),
    t = document.createElement("time");
  row.className = "log";
  t.textContent = new Date().toLocaleTimeString("vi-VN", { hour12: false });
  row.append(t, s);
  const list = $("events");
  if (!list.children.length) list.textContent = "";
  list.prepend(row);
  if (list.children.length > 30) list.lastChild.remove();
}
function tag(id, s, cls) {
  $(id).textContent = s;
  $(id).className = "pill dot " + cls;
}
function plot(i, p, old, now) {
  const list = samples[i],
    dt = (now - previousTime) / 1000;
  if (!old || !online || dt <= 0 || p.rx < old.rx || p.tx < old.tx || dt > 10) {
    list.length = 0;
    $("rate" + i).textContent = "Chờ mẫu tiếp theo";
  } else {
    const rx = Math.round((p.rx - old.rx) / dt),
      tx = Math.round((p.tx - old.tx) / dt);
    list.push({ now, rx, tx });
    while (list.length && now - list[0].now > 60000) list.shift();
    $("rate" + i).textContent = "RX " + rx + " · TX " + tx + " B/s";
  }
  const max = Math.max(1, ...list.map((v) => Math.max(v.rx, v.tx)));
  for (const k of ["rx", "tx"]) {
    const coords = list.map((v) => [400 - (now - v.now) / 150, 68 - (62 * v[k]) / max]);
    const pts = coords.map((c) => c.join(",")).join(" ");
    $("line" + k + i).setAttribute("points", pts);
    $("area" + k + i).setAttribute(
      "points",
      coords.length >= 2
        ? `${coords[0][0]},70 ${pts} ${coords[coords.length - 1][0]},70`
        : "",
    );
  }
}
