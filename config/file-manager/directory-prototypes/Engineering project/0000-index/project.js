"use strict";

const lang = document.documentElement.lang;
const heading = document.querySelector("h1");

// Local browsers may deny file reads. Keep the actual directory name as a fallback.
function setTitle(text) {
  if (text) document.title = heading.textContent = text;
}
setTitle(decodeURIComponent(location.pathname.split("/").at(-3) || ""));

function loadImage(id, stems, extensions) {
  const image = document.getElementById(id);
  const sources = stems.flatMap(stem => extensions.map(extension => stem + "." + extension));
  const next = () => {
    if (sources.length) image.src = sources.shift();
    else image.removeAttribute("src");
  };
  image.onload = () => { image.hidden = false; };
  image.onerror = next;
  next();
}
loadImage("logo", ["company-logo"], ["svg", "png", "jpg", "jpeg", "webp"]);
loadImage("preview", ["01_" + lang, "01"], ["jpg", "jpeg", "png", "gif"]);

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
