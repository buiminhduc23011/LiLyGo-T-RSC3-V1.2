      names.forEach((name, i) => {
        const pins = "—";
        const head = `<div class="actions">${icon("serial")}<h2>${name}</h2></div>`;
        $("cards").insertAdjacentHTML(
          "beforeend",
          `<article>
 <div class="row p-head">${head}<span id="link${i}" class="pill dot">—</span></div>
 <div class="port-sub" id="desc${i}">—</div>
 <div class="stats">${["rx", "tx", "errors"].map((k, j) => `<div><small class="${k}">${["RX (byte)", "TX (byte)", "Lỗi"][j]}</small><b id="${k + i}">—</b></div>`).join("")}</div>
 <div class="chart-wrap">
  <svg class="chart" viewBox="0 0 400 70" preserveAspectRatio="none" aria-hidden="true">
    <polygon id="arearx${i}" fill="#005fb8" fill-opacity="0.08"/>
    <polygon id="areatx${i}" fill="#007a5a" fill-opacity="0.08"/>
    ${["rx", "tx"].map((k) => `<polyline class="${k}" id="line${k + i}" fill="none" stroke="currentColor" stroke-width="1.6" vector-effect="non-scaling-stroke"/>`).join("")}
  </svg>
  <div class="row" style="margin-top:6px"><small id="rate${i}">Chờ mẫu tiếp theo</small><small>Chu kỳ 60 giây</small></div>
 </div>
 <div class="port-kv">
  <div><small>Máy khách TCP</small><span id="peer${i}">—</span></div>
  <div><small>Hết giờ / Chặn</small><span id="diag${i}">0 / 0</span></div>
  <div><small>Phần cứng</small><span id="pins${i}">${pins}</span></div>
  <div><small>Chính sách</small><span id="pol${i}">—</span></div>
 </div>
 <div class="details" id="detail${i}">—</div></article>`,
        );
        $("editors").insertAdjacentHTML(
          "beforeend",
          `<article>
 <div class="row p-head">${head}<button type="button" class="link-btn" id="copy${i}">Sao chép từ ${names[1 - i]}</button></div>
 <div class="p-body">
  <div class="fields">${keys
    .slice(0, 7)
    .map((k) => field(k, i))
    .join("")}</div>
  <div id="rtu${i}" class="rtu-box"><h3>Tham số Modbus RTU</h3><div class="fields">${keys
    .slice(7)
    .map((k) => field(k, i))
    .join("")}</div><p>RTU ép khung 8 bit. Chế độ Chỉ đọc chỉ cho phép mã hàm FC01–04.</p></div>
  <small id="hint${i}" class="port-hint"></small>
 </div></article>`,
        );
        $("mode" + i).onchange = () => {
          sync(i);
          dirty();
        };
        $("copy" + i).onclick = () => {
          for (const k of keys) if (k !== "port") $(k + i).value = $(k + (1 - i)).value;
          sync(i);
          dirty();
          say("Đã sao chép sang " + name + " và giữ nguyên cổng TCP.");
        };
      });
