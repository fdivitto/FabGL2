// FabGL2 Web Flasher: builds the app cards from apps.json (written by tools/build_flasher.py)

(function () {
  "use strict";

  const serialSupported = "serial" in navigator;
  const state = { category: "", chip: "", search: "" };
  let data = null;

  if (!serialSupported)
    document.getElementById("unsupported").hidden = false;

  function el(tag, attrs, children) {
    const e = document.createElement(tag);
    for (const [k, v] of Object.entries(attrs || {})) {
      if (k === "text") e.textContent = v;
      else if (k === "class") e.className = v;
      else e.setAttribute(k, v);
    }
    for (const c of children || [])
      if (c) e.appendChild(c);
    return e;
  }

  function mb(bytes) {
    return (bytes / 1048576).toFixed(1) + " MB";
  }

  function card(app) {
    const shot = app.image
      ? el("div", { class: "shot" }, [el("img", { src: app.image, alt: app.name, loading: "lazy" })])
      : el("div", { class: "shot none", text: app.name.slice(0, 2).toUpperCase() });

    const tags = el("div", { class: "tags" });
    for (const b of app.builds)
      tags.appendChild(el("span", { class: "tag chip", text: b.chipFamily + " \u00b7 " + mb(b.size), title: "Firmware size" }));
    for (const u of (app.uses || "").split(/,(?![^()]*\))/).map(s => s.trim()).filter(s => s))
      tags.appendChild(el("span", { class: "tag", text: u }));

    let install;
    if (serialSupported) {
      install = el("esp-web-install-button", { manifest: app.manifest }, [
        el("button", { slot: "activate", text: "Install" }),
        el("span", { slot: "not-allowed", class: "unsupported-note", text: "Open this page over HTTPS to install." }),
      ]);
    } else {
      install = el("button", { class: "install", disabled: "", text: "Needs Chrome or Edge" });
    }

    return el("article", { class: "card", id: app.name }, [
      shot,
      el("div", { class: "body" }, [
        el("h3", {}, [el("a", { href: app.readme, target: "_blank", rel: "noopener", text: app.name, title: "App page: usage, keys, hardware" })]),
        el("p", { class: "desc", text: app.description }),
        tags,
        install,
      ]),
    ]);
  }

  function matches(app) {
    if (state.chip && !app.builds.some(b => b.chipFamily === state.chip))
      return false;
    if (state.search) {
      const text = (app.name + " " + app.description + " " + (app.uses || "")).toLowerCase();
      if (!state.search.split(/\s+/).every(w => text.includes(w)))
        return false;
    }
    return true;
  }

  function render() {
    const root = document.getElementById("apps");
    root.textContent = "";
    let shown = 0;
    for (const cat of data.categories) {
      if (state.category && state.category !== cat.id)
        continue;
      const apps = cat.apps.filter(matches);
      if (!apps.length)
        continue;
      shown += apps.length;
      root.appendChild(el("section", { class: "category" }, [
        el("h2", { text: cat.title }),
        cat.intro ? el("p", { text: cat.intro }) : null,
        el("div", { class: "grid" }, apps.map(card)),
      ]));
    }
    if (!shown)
      root.appendChild(el("p", { class: "empty", text: "No app matches." }));
  }

  function renderFilters() {
    const box = document.getElementById("filters");
    const items = [{ id: "", title: "All" }].concat(data.categories.map(c => ({ id: c.id, title: c.title })));
    for (const it of items) {
      const b = el("button", { text: it.title, type: "button" });
      if (it.id === state.category) b.classList.add("active");
      b.addEventListener("click", () => {
        state.category = it.id;
        for (const x of box.children) x.classList.remove("active");
        b.classList.add("active");
        render();
      });
      box.appendChild(b);
    }
  }

  // #AppName in the address: show that app and highlight it
  function showHash() {
    const name = decodeURIComponent(location.hash.slice(1));
    if (!name)
      return;
    const target = document.getElementById(name);
    if (!target)
      return;
    target.scrollIntoView({ behavior: "smooth", block: "center" });
    target.classList.add("highlight");
    setTimeout(() => target.classList.remove("highlight"), 2500);
  }

  document.getElementById("chip").addEventListener("change", e => { state.chip = e.target.value; render(); });
  document.getElementById("search").addEventListener("input", e => { state.search = e.target.value.trim().toLowerCase(); render(); });
  window.addEventListener("hashchange", showHash);

  fetch("apps.json")
    .then(r => r.json())
    .then(json => {
      data = json;
      const count = data.categories.reduce((n, c) => n + c.apps.length, 0);
      document.getElementById("version").textContent =
        "FabGL2 " + data.version + " \u00b7 " + count + " apps \u00b7 built " + data.date;
      renderFilters();
      render();
      showHash();
    })
    .catch(() => {
      document.getElementById("apps").innerHTML = '<p class="empty">Cannot load the app list (apps.json).</p>';
    });
})();
