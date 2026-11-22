const $ = (id) => document.getElementById(id);
function setMsg(el, text, kind) {
  if (!el) return;
  el.textContent = text || "";
  el.className = "msg" + (kind ? " " + kind : "");
}
async function postRaw(url, body) {
  const r = await fetch(url, { method: "POST", body });
  const t = await r.text();
  if (!r.ok) throw new Error(t ? t : ("HTTP " + r.status));
  try { return JSON.parse(t); } catch { return {}; }
}
async function upload(file) {
  if (!file) return;
  if (!/\.c7s$/i.test(file.name)) { setMsg($("uploadMsg"), "Only .C7S files are accepted.", "err"); return; }
  setMsg($("uploadMsg"), "Uploading " + file.name + "…", "");
  try {
    const d = await postRaw("/api/upload?name=" + encodeURIComponent(file.name), file);
    setMsg($("uploadMsg"), "Uploaded " + (d.name || file.name) + ".", "ok");
  } catch (e) { setMsg($("uploadMsg"), "Upload failed: " + e.message, "err"); }
}
async function updateNro(file) {
  if (!file) return;
  if (!/\.nro$/i.test(file.name)) { setMsg($("nroMsg"), "Only .nro files are accepted.", "err"); return; }
  setMsg($("nroMsg"), "Uploading " + file.name + "…", "");
  try {
    const d = await postRaw("/api/update", file);
    setMsg($("nroMsg"), "Staged. Reopen C7S-Loader from hbmenu.", "ok");
  } catch (e) { setMsg($("nroMsg"), "Update failed: " + e.message, "err"); }
}
(function wire() {
  const drop = $("drop"), file = $("file");
  $("browse").addEventListener("click", () => file.click());
  file.addEventListener("change", () => { upload(file.files[0]); file.value = ""; });
  ["dragenter", "dragover"].forEach((ev) => drop.addEventListener(ev, (e) => { e.preventDefault(); drop.style.borderColor = "#5a86d8"; }));
  ["dragleave", "drop"].forEach((ev) => drop.addEventListener(ev, (e) => { e.preventDefault(); drop.style.borderColor = ""; }));
  drop.addEventListener("drop", (e) => { upload(e.dataTransfer.files[0]); });
  const nf = $("nroFile");
  $("nroBrowse").addEventListener("click", () => nf.click());
  nf.addEventListener("change", () => { updateNro(nf.files[0]); nf.value = ""; });
  $("debugBtn").addEventListener("click", async () => {
    try { const r = await fetch("/api/debug"); $("debugOut").textContent = await r.text(); }
    catch (e) { $("debugOut").textContent = "Error: " + e.message; }
  });
})();
