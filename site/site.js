// Puts the visitor's own system first, and looks models up in the Mac driver's list.
if (/Windows/.test(navigator.userAgent)) {
  const mac = document.getElementById("mac"), win = document.getElementById("windows");
  win.classList.add("main");
  mac.classList.remove("main");
  win.after(mac);
}

const box = document.getElementById("model"), answer = document.getElementById("answer");
const report = "https://github.com/ilhamfadheel/printerrevived/issues/new?template=scanner-report.yml";
const start = answer.innerHTML;
const plain = (s) => s.toLowerCase().replace(/\b(hp|hewlett|packard|series|all in one|all-in-one|printer|scanner)\b/g, "").replace(/[^a-z0-9]/g, "");
let models;

const link = (text, href) => Object.assign(document.createElement("a"), { textContent: text, href });

async function look() {
  const wanted = plain(box.value);
  if (wanted.length < 2) { answer.innerHTML = start; return; }
  try {
    models ??= await (await fetch("models.json")).json();
  } catch {
    answer.replaceChildren("The list could not be loaded. ", link("Read it here", "scanners/"), ".");
    return;
  }
  if (plain(box.value) !== wanted) return;
  const hits = models.filter(([name]) => plain(name).includes(wanted));
  const exact = hits.find(([name]) => plain(name) === wanted) ?? (hits.length === 1 ? hits[0] : null);
  if (exact) {
    const [name, tested] = exact;
    const mac = tested === "printerrevived" ? "its series has been scanned with PrinterRevived."
      : tested === "driver" ? "its series has been scanned with this driver."
      : "the driver covers it, but nobody has tried it yet.";
    answer.replaceChildren(`${name} on a Mac: ${mac} On Windows, install its Windows driver first. `, link("Tell us how it goes", report), ".");
  } else if (hits.length) {
    const names = hits.slice(0, 6).map(([name]) => name).join(", ");
    answer.replaceChildren(`${hits.length} models match: ${names}${hits.length > 6 ? " and more" : ""}.`);
  } else {
    answer.replaceChildren("Not on the Mac list, so it probably won't work on a Mac. It may still work on Windows if Windows can see it. ", link("Tell us about your scanner", report), ".");
  }
}
box.addEventListener("input", look);
