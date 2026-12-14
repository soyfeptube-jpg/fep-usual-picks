// fep's usual picks — site logic: language (ES/EN), plugin cards, download links.
// Downloads come from the latest GitHub Release of this repo (built by .github/workflows/build.yml).
// Downloads and images live in the project's Vercel Blob store.
const BLOB = "https://ceeramjvwbcthx6m.public.blob.vercel-storage.com";
const DL = (file) => `${BLOB}/downloads/${file}`;
// Which systems already have installers uploaded (the rest show "coming soon").
const AVAIL = { mac: false, win: false, linux: true };

const PLUGINS = [
  { id: "snap", name: "SNAP", acc: "#38e8c6",
    tag: { es: "afinación", en: "pitch correction" },
    desc: { es: "Afinador automático en tiempo real. De natural a robot con una perilla.", en: "Real-time pitch correction. From natural to robot with one knob." },
    feat: { es: ["Tonalidad y escala (9 escalas)", "Velocidad, Natural y Vibrato", "Footswitch ROBOT para hard-tune", "Formant, Transpose y Detune en Tech"],
            en: ["Key and scale (9 scales)", "Speed, Natural and Vibrato", "ROBOT footswitch for hard-tune", "Formant, Transpose and Detune in Tech"] } },
  { id: "sculpt", name: "SCULPT", acc: "#ffb547",
    tag: { es: "editor de notas", en: "note editor" },
    desc: { es: "Capturá tu toma y mové cada nota con el mouse, como en un editor de notas.", en: "Capture your take and drag every note with the mouse, like a note editor." },
    feat: { es: ["Cada nota como un bloque arrastrable", "Pitch Center y Drift para todo el take", "SNAP NOTES a la escala en un clic", "Sin latencia: suena en sync con el DAW"],
            en: ["Every note as a draggable blob", "Pitch Center and Drift for the whole take", "SNAP NOTES to the scale in one click", "Zero latency: plays in sync with the DAW"] } },
  { id: "statik", name: "STATIK", acc: "#2ad4ff",
    tag: { es: "voz de radio", en: "radio voice" },
    desc: { es: "Walkie-talkie, teléfono, megáfono y radio vieja. Primo de SQUAWK.", en: "Walkie-talkie, phone, megaphone and old radio. SQUAWK's cousin." },
    feat: { es: ["Dirt, Static y Squelch", "Roger beep en footswitch", "Curva de la banda en pantalla", "Bits, Crush y Squash en Tech"],
            en: ["Dirt, Static and Squelch", "Roger beep on a footswitch", "Band curve on the screen", "Bits, Crush and Squash in Tech"] } },
  { id: "coro", name: "CORO", acc: "#d8f25c",
    tag: { es: "coro · cancha · nenes", en: "choir · stadium · kids" },
    desc: { es: "Convertí una voz o un sinte en un coro, en una cancha cantando o en un coro de nenes.", en: "Turn one voice or synth into a choir, a stadium crowd or a kids' choir." },
    feat: { es: ["Fuente: Voz o Sinte", "Modo: Coro, Cancha o Nenes", "Hasta 16 voces + octavas", "Footswitch BIG para agrandar el grupo"],
            en: ["Source: Voice or Synth", "Mode: Choir, Stadium or Kids", "Up to 16 singers + octaves", "BIG footswitch for a bigger group"] } },
  { id: "swell", name: "SWELL", acc: "#7cc4ff",
    tag: { es: "riser en reversa", en: "reverse riser" },
    desc: { es: "Elegís el pasaje y te arma un riser en reversa que termina justo cuando arranca.", en: "Pick the passage and it builds a reverse riser that ends right where it starts." },
    feat: { es: ["Largo en beats de tu tema", "Rise, Filter y Pitch Up", "Preview, Guardar WAV y arrastrar al DAW", "Gap para el efecto 'suck'"],
            en: ["Length in beats of your song", "Rise, Filter and Pitch Up", "Preview, Save WAV and drag to the DAW", "Gap for the 'suck' effect"] } },
  { id: "chop", name: "CHOP", acc: "#ff5470",
    tag: { es: "stutter", en: "stutter" },
    desc: { es: "Stutter al tempo: mantenés el footswitch o lo dejás glitchear solo.", en: "Tempo stutter: hold the footswitch or let it glitch on its own." },
    feat: { es: ["De 1/4 a 1/64 y tresillos", "Modo Hold o Auto", "Gate y Pitch por repetición", "Ramp, Reverse, Decay y Filter en Tech"],
            en: ["From 1/4 to 1/64 and triplets", "Hold or Auto mode", "Gate and Pitch per repeat", "Ramp, Reverse, Decay and Filter in Tech"] } },
  { id: "pulse", name: "PULSE", acc: "#b98cff",
    tag: { es: "LFO", en: "LFO" },
    desc: { es: "LFO al tempo: pump tipo sidechain, trémolo, filtro, paneo o vibrato.", en: "Tempo LFO: sidechain-style pump, tremolo, filter, pan or vibrato." },
    feat: { es: ["8 formas de onda (Pump incluida)", "Volumen, Filtro, Paneo o Pitch", "Sync al tema o libre en Hz", "Footswitch HALF TIME"],
            en: ["8 shapes (including Pump)", "Volume, Filter, Pan or Pitch", "Song sync or free Hz", "HALF TIME footswitch"] } },
  { id: "spacio", name: "SPACIO", acc: "#6ff0d6",
    tag: { es: "reverb", en: "reverb" },
    desc: { es: "Reverb lindo: room, plate, hall, catedral y shimmer, con FREEZE.", en: "Lush reverb: room, plate, hall, cathedral and shimmer, with FREEZE." },
    feat: { es: ["5 espacios", "Size, Decay, Tone y Pre-Delay", "FREEZE en footswitch", "Shimmer, Ducking y Early en Tech"],
            en: ["5 spaces", "Size, Decay, Tone and Pre-Delay", "FREEZE on a footswitch", "Shimmer, Ducking and Early in Tech"] } },
];

const T = {
  es: {
    "nav.plugins": "Plugins", "nav.install": "Instalar", "nav.faq": "Preguntas",
    "hero.eyebrow": "8 PLUGINS · VST3 · AU · STANDALONE",
    "hero.lead": "Los plugins que uso siempre, en un solo pack. Fáciles en modo normal, profundos en modo Tech, con presets hechos y una sección de presets míos.",
    "hero.cta": "Descargar todo", "hero.see": "Ver los plugins", "hero.fine": "Gratis · Mac (Apple Silicon e Intel) · Windows · Linux",
    "plugins.title": "Los 8 pedales", "plugins.sub": "Cada uno se puede bajar solo, o todos juntos con el instalador.",
    "install.title": "Instalar en 1 minuto",
    "install.allMac": "Instalador con los 8 · .dmg", "install.allWin": "Instalador con los 8 · .exe", "install.allLinux": "Instalador con los 8 · .tar.gz",
    "install.s1t": "Bajá el instalador", "install.s1": "El de los 8, o el de un solo plugin desde su tarjeta.",
    "install.s2t": "Abrí \"FUP Installer\"", "install.s2": "En Mac, la primera vez: Ajustes del Sistema › Privacidad y seguridad › \"Abrir igualmente\". En Windows: \"Más información › Ejecutar de todas formas\".",
    "install.s3t": "Elegí y tocá Instalar", "install.s3": "Marcá los plugins que quieras (o todos), elegí VST3 / AU / apps sueltas.",
    "install.s4t": "Abrí tu DAW", "install.s4": "Buscá \"FUP\" (fabricante: Fep). Si no aparece, re-escaneá los plugins.",
    "install.sa": "App suelta", "install.saText": "Para probar sin abrir un DAW (Mac, Windows, Linux).",
    "install.pt": "AAX necesita el SDK de Avid y firma PACE: todavía no viene en el pack.",
    "faq.title": "Preguntas",
    "faq.q1": "¿Es gratis?", "faq.a1": "Sí. Los 8 plugins y el instalador son gratis.",
    "faq.q2": "¿Qué es el modo Tech?", "faq.a2": "Cada pedal muestra solo lo importante. Si prendés TECH MODE aparecen todos los controles avanzados abajo.",
    "faq.q3": "¿Qué son los \"Fep's Picks\"?", "faq.a3": "Una categoría de presets aparte con los ajustes que uso yo. Tocá la pantalla del pedal para verlos.",
    "faq.q4": "¿Cómo uso SCULPT y SWELL?", "faq.a4": "Los dos \"escuchan\" tu pista: prendé CAPTURE, dale play en el DAW y listo. SCULPT te muestra cada nota para moverla; SWELL arma un riser en reversa que termina justo donde empieza el pasaje (y lo podés guardar como WAV o arrastrar al DAW).",
    "faq.q5": "¿Dónde se instalan?", "faq.a5": "Mac: ~/Library/Audio/Plug-Ins (VST3 y Components). Windows: C:\\Program Files\\Common Files\\VST3. Linux: ~/.vst3.",
    "faq.q6": "¿Cómo desinstalo?", "faq.a6": "Abrí FUP Installer, elegí los plugins y tocá Desinstalar.",
    "foot.made": "Creado por Fep",
    "card.only": "Solo este plugin", "card.yours": "tu sistema", "card.soon": "Próximamente",
  },
  en: {
    "nav.plugins": "Plugins", "nav.install": "Install", "nav.faq": "FAQ",
    "hero.eyebrow": "8 PLUGINS · VST3 · AU · STANDALONE",
    "hero.lead": "The plugins I always reach for, in one pack. Easy in Normal mode, deep in Tech mode, with ready-made presets and a section of my own.",
    "hero.cta": "Download all", "hero.see": "See the plugins", "hero.fine": "Free · Mac (Apple Silicon & Intel) · Windows · Linux",
    "plugins.title": "The 8 pedals", "plugins.sub": "Grab each one on its own, or all of them with the installer.",
    "install.title": "Install in 1 minute",
    "install.allMac": "Installer with all 8 · .dmg", "install.allWin": "Installer with all 8 · .exe", "install.allLinux": "Installer with all 8 · .tar.gz",
    "install.s1t": "Download the installer", "install.s1": "The one with all 8, or a single plugin from its card.",
    "install.s2t": "Open \"FUP Installer\"", "install.s2": "On Mac, the first time: System Settings › Privacy & Security › \"Open Anyway\". On Windows: \"More info › Run anyway\".",
    "install.s3t": "Pick and press Install", "install.s3": "Tick the plugins you want (or all), choose VST3 / AU / standalone apps.",
    "install.s4t": "Open your DAW", "install.s4": "Look for \"FUP\" (manufacturer: Fep). If it's missing, rescan plugins.",
    "install.sa": "Standalone", "install.saText": "Try them without a DAW (Mac, Windows, Linux).",
    "install.pt": "AAX needs Avid's SDK and PACE signing: not in the pack yet.",
    "faq.title": "FAQ",
    "faq.q1": "Is it free?", "faq.a1": "Yes. All 8 plugins and the installer are free.",
    "faq.q2": "What is Tech mode?", "faq.a2": "Each pedal shows only what matters. Turn on TECH MODE and every advanced control appears below.",
    "faq.q3": "What are \"Fep's Picks\"?", "faq.a3": "A separate preset category with the settings I use. Click the pedal's screen to see them.",
    "faq.q4": "How do I use SCULPT and SWELL?", "faq.a4": "Both \"listen\" to your track: turn CAPTURE on and press play in your DAW. SCULPT shows every note so you can move it; SWELL builds a reverse riser that ends right where the passage starts (save it as WAV or drag it into the DAW).",
    "faq.q5": "Where do they install?", "faq.a5": "Mac: ~/Library/Audio/Plug-Ins (VST3 and Components). Windows: C:\\Program Files\\Common Files\\VST3. Linux: ~/.vst3.",
    "faq.q6": "How do I uninstall?", "faq.a6": "Open FUP Installer, pick the plugins and press Uninstall.",
    "foot.made": "Made by Fep",
    "card.only": "Just this plugin", "card.yours": "your system", "card.soon": "Coming soon",
  },
};

const OS = (() => {
  const p = (navigator.userAgentData?.platform || navigator.platform || navigator.userAgent).toLowerCase();
  if (p.includes("mac")) return "mac";
  if (p.includes("win")) return "win";
  if (p.includes("linux") && !/android/i.test(navigator.userAgent)) return "linux";
  return "mac";
})();
const OS_FILE = { mac: "macOS.dmg", win: "Windows.exe", linux: "Linux.tar.gz" };
const OS_NAME = { mac: "macOS", win: "Windows", linux: "Linux" };

let lang = (() => {
  try { const s = localStorage.getItem("fup-lang"); if (s) return s; } catch (e) {}
  return (navigator.language || "es").toLowerCase().startsWith("es") ? "es" : "en";
})();

function renderCards() {
  const grid = document.getElementById("grid");
  const tpl = document.getElementById("card-tpl");
  grid.innerHTML = "";
  for (const p of PLUGINS) {
    const n = tpl.content.firstElementChild.cloneNode(true);
    n.style.setProperty("--acc", p.acc);
    n.id = p.id;
    const img = n.querySelector("img");
    img.src = `${BLOB}/site/img/${p.id}.webp`; img.alt = `FUP ${p.name}`;
    n.querySelector("h3").textContent = p.name;
    n.querySelector(".tag").textContent = p.tag[lang];
    n.querySelector(".desc").textContent = p.desc[lang];
    const ul = n.querySelector(".feat");
    for (const f of p.feat[lang]) { const li = document.createElement("li"); li.textContent = f; ul.appendChild(li); }
    const dls = n.querySelector(".dls");
    for (const os of ["mac", "win", "linux"]) {
      const a = document.createElement(AVAIL[os] ? "a" : "span");
      const cap = p.name[0] + p.name.slice(1).toLowerCase();
      a.className = "dl" + (os === OS ? " mine" : "") + (AVAIL[os] ? "" : " soon");
      if (AVAIL[os]) a.href = DL(`FUP-${cap}-${OS_FILE[os]}`);
      a.innerHTML = `<span class="os">${OS_NAME[os]}</span><span>${AVAIL[os] ? T[lang]["card.only"] : T[lang]["card.soon"]}</span>`;
      dls.appendChild(a);
    }
    grid.appendChild(n);
  }
}

function applyLang() {
  document.documentElement.lang = lang;
  for (const el of document.querySelectorAll("[data-i18n]")) {
    const v = T[lang][el.dataset.i18n];
    if (v) el.textContent = v;
  }
  for (const b of document.querySelectorAll(".lang button")) b.classList.toggle("on", b.dataset.lang === lang);
  document.getElementById("cta-os").textContent = "· " + OS_NAME[OS];
  renderCards();
  for (const a of document.querySelectorAll(".dl-all .dl.soon")) {
    const last = a.lastElementChild; if (last) last.textContent = T[lang]["card.soon"];
  }
}

function wireDownloads() {
  for (const a of document.querySelectorAll("[data-asset]")) {
    const os = Object.keys(OS_FILE).find((k) => a.dataset.asset.endsWith(OS_FILE[k]));
    if (AVAIL[os]) a.href = DL(a.dataset.asset);
    else { a.removeAttribute("href"); a.classList.add("soon"); }
    if (os === OS) a.classList.add("mine");
  }
  document.getElementById("cta-main").href = AVAIL[OS] ? DL(`FUP-Installer-${OS_FILE[OS]}`) : "#install";
}

for (const b of document.querySelectorAll(".lang button"))
  b.addEventListener("click", () => { lang = b.dataset.lang; try { localStorage.setItem("fup-lang", lang); } catch (e) {} applyLang(); });

wireDownloads();
applyLang();
