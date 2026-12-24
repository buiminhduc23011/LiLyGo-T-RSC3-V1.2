const dropZone = $("fwDrop");
let updating = false;
const fwErrors = {
  bad_size: "Kích thước file không phù hợp với vùng cập nhật.",
  wrong_image: "File không phù hợp với chip hoặc cấu hình bo hiện tại.",
  bad_version: "Phiên bản phải có dạng 1.2.3.",
  not_newer: "Hãy chọn bản mới hơn phiên bản đang chạy.",
  verify: "Kiểm tra firmware thất bại. Bản đang chạy vẫn được giữ.",
  interrupted: "Tải lên bị gián đoạn. Kiểm tra kết nối rồi thử lại.",
  write: "Không ghi được vùng dự phòng. Bản đang chạy vẫn được giữ.",
  boot: "Không đặt được vùng khởi động mới.",
  begin: "Không mở được vùng dự phòng.",
  no_slot: "Bo chưa có vùng dự phòng OTA.",
  not_ready: "Bo chưa sẵn sàng nhận firmware.",
};
function fwStage(step, text, percent = null) {
  $("fwPanel").hidden = false;
  $("fwDropTitle").textContent = step < 0 ? "Kéo thả file .bin vào đây" :
    step === 4 ? "Cập nhật hoàn tất" : "Đang cập nhật firmware";
  $("fwDropNote").textContent = step < 0 ? "Hoặc bấm để chọn file từ thiết bị" :
    step === 4 ? "Đăng nhập lại để tiếp tục sử dụng" : "Giữ nguồn và kết nối, không đóng trang";
  $("fwLimit").hidden = step >= 0;
  $("fwState").textContent = text;
  $("fwState").className = step < 0 ? "st-bad" : step === 4 ? "st-ok" : "";
  [...$("fwSteps").children].forEach((el,i) => {
    el.classList.toggle("done", i < step || step === 4);
    if (i === step && step < 4) el.setAttribute("aria-current","step");
    else el.removeAttribute("aria-current");
  });
  const bar = $("fwProgress");
  bar.hidden = step < 0;
  if (percent == null) bar.removeAttribute("value");
  else bar.value = percent;
  $("fwPercent").textContent = percent == null ? "" : percent + "%";
}
const versionParts = s => {
  if (!/^(0|[1-9]\d{0,4})\.(0|[1-9]\d{0,4})\.(0|[1-9]\d{0,4})$/.test(s))
    throw Error(fwErrors.bad_version);
  const parts = s.split(".").map(Number);
  if (parts.some(x => x > 65535)) throw Error(fwErrors.bad_version);
  return parts;
};
async function inspectFirmware(file, fw) {
  if (!/\.bin$/i.test(file.name) || file.size < 4096 || file.size > fw.maxSize)
    throw Error(!/\.bin$/i.test(file.name) ? "Chỉ nhận một file .bin." : fwErrors.bad_size);
  // ESP-IDF image + first segment header occupy 32 bytes before esp_app_desc_t.
  const data = new DataView(await file.slice(0, 288).arrayBuffer());
  const field = offset => new TextDecoder().decode(new Uint8Array(data.buffer,offset,32)).split("\0")[0];
  if (data.getUint8(0) !== 0xe9 || data.getUint16(12,true) !== (fw.chipId ?? 5) || data.getUint8(23) !== 1 ||
      data.getUint32(32,true) !== 0xabcd5432 || field(80) !== fw.project)
    throw Error(fwErrors.wrong_image + " " + (current.cpuModel || fw.project));
  const version = field(48), next = versionParts(version), old = versionParts(fw.version);
  const i = next.findIndex((x,j) => x !== old[j]);
  if (i < 0 || next[i] < old[i]) throw Error(fwErrors.not_newer);
  return version;
}
function uploadFirmware(file) {
  return new Promise((resolve,reject) => {
    const req = new XMLHttpRequest();
    req.open("POST","/firmware");
    req.timeout = 180000;
    req.setRequestHeader("X-RSC3","1");
    req.setRequestHeader("Content-Type","application/octet-stream");
    req.upload.onprogress = e => {
      const sent = Math.min(file.size,e.loaded);
      fwStage(1,"Đã gửi " + Math.ceil(sent/1024) + " / " + Math.ceil(file.size/1024) + " KiB",
        Math.min(99,Math.floor(sent*100/file.size)));
    };
    let transferred = false;
    req.upload.onload = () => {
      transferred = true;
      fwStage(2,"Đang ghi và xác minh firmware trên bo…");
    };
    // A reboot can close the HTTP connection after the last byte was sent.
    req.onerror = req.ontimeout = () => transferred ? resolve() : reject(Error(fwErrors.interrupted));
    req.onabort = () => reject(Error(fwErrors.interrupted));
    req.onload = () => {
      if (req.status === 200 && req.responseText === "REBOOT") return resolve();
      reject(Error(req.status === 401 ? "Phiên đăng nhập đã hết hạn." :
        fwErrors[req.responseText.trim()] || "Bo từ chối cập nhật. Kiểm tra lại file."));
    };
    fwStage(1,"Đang tải firmware lên bo…",0);
    req.send(file);
  });
}
async function waitForBoot(version) {
  const started = Date.now();
  $("live").textContent = "Khởi động lại";
  while (Date.now() - started < 90000) {
    fwStage(3,"Đang chờ bo chạy v" + version + " · " + Math.floor((Date.now()-started)/1000) + " giây");
    await new Promise(r => setTimeout(r,1800));
    const controller = new AbortController();
    const timeout = setTimeout(() => controller.abort(),3500);
    let running;
    try {
      const r = await fetch("/",{cache:"no-store",signal:controller.signal});
      if (r.ok) running = r.headers.get("X-Gateway-Version");
    } catch { /* Wi-Fi reconnects while the controller boots. */ }
    finally { clearTimeout(timeout); }
    if (!running) continue;
    if (running !== version && Date.now() - started < 6000) continue;
    if (running !== version)
      throw Error("Bo đang chạy v" + running + ". Chưa áp dụng được v" + version + ".");
    $("live").textContent = "Trực tuyến";
    $("fwCurrent").textContent = "Đang chạy v" + running;
    $("fwBrand").textContent = "FW " + running;
    $("fwSlot").textContent = current.hostname + " · Vùng " + (current.firmware.slot === "ota_0" ? "B" : "A");
    fwStage(4,"Đã cập nhật thành công lên v" + running + ".",100);
    return;
  }
  $("live").textContent = "Chưa kết nối";
  throw Error("Chưa xác nhận được phiên bản mới. Kết nối lại mạng của bo rồi kiểm tra trước khi thử lại.");
}
async function updateFirmware(files) {
  if (saving || updating || !files.length) return;
  $("fwName").textContent = "";
  if (files.length !== 1) return fwStage(-1,"Chỉ chọn một file .bin.");
  if (!online || !current?.firmware?.maxSize) return fwStage(-1,"Chưa kết nối được bo hỗ trợ OTA.");
  if (!$("bar").hidden) return fwStage(-1,"Hãy lưu hoặc hoàn tác thay đổi trước khi cập nhật.");
  const file = files[0], fw = current.firmware;
  updating = saving = true;
  ++pollId;
  clearTimeout(nextPoll);
  $("controls").disabled = true;
  document.querySelectorAll("nav button, #logout").forEach(b => b.disabled = true);
  $("fwName").textContent = file.name;
  let rebooting = false;
  try {
    fwStage(0,"Kiểm tra loại file và phiên bản…");
    const version = await inspectFirmware(file,fw);
    $("fwName").textContent = file.name + " · v" + fw.version + " → v" + version;
    await uploadFirmware(file);
    rebooting = true;
    await waitForBoot(version);
  } catch (err) {
    fwStage(-1,err.message);
  } finally {
    updating = false;
    $("fwFile").value = "";
    if (rebooting) {
      dropZone.hidden = true;
      $("fwReturn").hidden = false;
      $("fwReturn").focus();
    } else {
      saving = false;
      $("controls").disabled = false;
      document.querySelectorAll("nav button, #logout").forEach(b => b.disabled = false);
      schedule();
    }
  }
}
window.addEventListener("beforeunload", e => {
  if (updating) { e.preventDefault(); e.returnValue = ""; }
});
dropZone.onclick = () => $("fwFile").click();
$("fwFile").onchange = e => {
  const files = Array.from(e.target.files);
  e.target.value = "";
  updateFirmware(files);
};
for (const event of ["dragover","drop"]) window.addEventListener(event,e => {
  if (e.dataTransfer.types.includes("Files")) e.preventDefault();
});
dropZone.ondragover = e => { e.preventDefault(); dropZone.classList.add("drag"); };
dropZone.ondragleave = () => dropZone.classList.remove("drag");
dropZone.ondrop = e => {
  e.preventDefault();
  dropZone.classList.remove("drag");
  updateFirmware(e.dataTransfer.files);
};
$("logout").onclick = async () => {
  if (saving || (!$("bar").hidden && !confirm("Bỏ thay đổi và đăng xuất?"))) return;
  try {
    const r = await post("/logout");
    if (!r.ok && r.status !== 401) throw Error();
    location.replace("/");
  } catch {
    say("Không thể đăng xuất. Kiểm tra kết nối.");
  }
};
