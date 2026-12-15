"use strict";

const lang = document.documentElement.lang;
const heading = document.querySelector("h1");
const preview = document.getElementById("preview");

// Local browsers may deny file reads. Keep the actual directory name as a fallback.
function setTitle(text) {
  if (text) document.title = heading.textContent = text;
}
setTitle(decodeURIComponent(location.pathname.split("/").at(-3) || ""));

function loadPreview() {
  const sources = ["01_" + lang, "01"].flatMap(stem =>
    ["jpg", "jpeg", "png", "gif"].map(extension => stem + "." + extension));
  const next = () => {
    if (sources.length) preview.src = sources.shift();
    else {
      preview.removeAttribute("src");
      document.querySelector("main p").hidden = false;
    }
  };
  preview.onload = () => { preview.hidden = false; };
  preview.onerror = next;
  next();
}
loadPreview();

// Read only directory labels. Project names are plain text, including quotes and '&'.
const request = new XMLHttpRequest();
request.open("GET", "metadata.ini");
request.overrideMimeType("text/plain; charset=utf-8");
request.onload = () => {
  let directory = false;
  const labels = new Map();
  for (const line of request.responseText.split(/\r?\n/)) {
    if (line.trim().startsWith("[")) directory = line.trim() === "[Directory]";
    const match = directory && line.match(/^Label(?:[\\/]+([a-z]{2}))?\s*=(.*)$/);
    if (!match) continue;
    const label = match[2].trim().replace(/^"(.*)"$/, "$1")
      .replace(/\\(["\\])/g, "$1").replace(/^@@/, "@");
    labels.set(match[1], label);
  }
  setTitle(labels.get(lang) || labels.get(undefined));
};
request.send();
