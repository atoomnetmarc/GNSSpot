// GNSSpot - live position map hero, GNSS card, GNSS tab (MQTT, NMEA, AP password, reboot, factory reset) and Display tab (TFT screenshot, toggles, BIOS boot).
(function () {
  "use strict";

  var MAPLIBRE = "https://cdn.jsdelivr.net/npm/maplibre-gl@5.24.0/dist/maplibre-gl.";
  var MAP_STYLE = "https://basemaps.cartocdn.com/gl/dark-matter-gl-style/style.json";

  var screenshotUrl = null;
  var position = null;
  var fix = false;
  var marker = null;

  function byId(id) {
    return document.getElementById(id);
  }

  /* POST form fields to an app route and show the result. */
  function post(url, fields, message) {
    return fetch(url, { method: "POST", body: new URLSearchParams(fields) }).then(function (r) {
      return r
        .json()
        .catch(function () {
          return {};
        })
        .then(function (j) {
          DevicePortal.toast(r.ok ? message : r.status === 401 ? "Locked" : j.error || "Failed", !r.ok);
          return r.ok;
        });
    });
  }

  function loadSettings() {
    fetch("/api/settings")
      .then(function (r) {
        return r.json();
      })
      .then(function (s) {
        byId("mqtt-host").value = s.mqttHost;
        byId("mqtt-port").value = s.mqttPort;
        byId("mqtt-user").value = s.mqttUser;
        byId("mqtt-pass").placeholder = s.hasMqttPass ? "Unchanged" : "";
        byId("mqtt-base").value = s.mqttBase;
        byId("nmea-tcp").checked = s.nmeaTcp;
        byId("nmea-mdns").checked = s.nmeaMdns;
        byId("nmea-mqtt").checked = s.nmeaMqtt;
      });
  }

  function saveSettings(e) {
    e.preventDefault();
    var fields = {
      mqttHost: byId("mqtt-host").value.trim(),
      mqttPort: byId("mqtt-port").value.trim(),
      mqttUser: byId("mqtt-user").value,
      mqttBase: byId("mqtt-base").value.trim(),
      nmeaTcp: byId("nmea-tcp").checked,
      nmeaMdns: byId("nmea-mdns").checked,
      nmeaMqtt: byId("nmea-mqtt").checked,
    };
    if (byId("mqtt-pass").value) fields.mqttPass = byId("mqtt-pass").value;
    if (byId("ap-pass").value) fields.apPass = byId("ap-pass").value;
    post("/api/settings", fields, "Saved. Reboot to apply.").then(function (ok) {
      if (!ok) return;
      byId("mqtt-pass").value = "";
      byId("ap-pass").value = "";
      loadSettings();
    });
  }

  /* ILI9341 readRect() returns big-endian RGB565; swap the bytes of each pixel. */
  function drawRgb565(canvas, pixels, width, height) {
    canvas.width = width;
    canvas.height = height;
    var ctx = canvas.getContext("2d");
    var img = ctx.createImageData(width, height);
    for (var i = 0; i < width * height; i++) {
      var rgb = ((pixels[i] & 0xff) << 8) | (pixels[i] >> 8);
      img.data[i * 4] = ((rgb >> 11) & 0x1f) << 3;
      img.data[i * 4 + 1] = ((rgb >> 5) & 0x3f) << 2;
      img.data[i * 4 + 2] = (rgb & 0x1f) << 3;
      img.data[i * 4 + 3] = 255;
    }
    ctx.putImageData(img, 0, 0);
  }

  function capture() {
    var width = 0;
    var height = 0;
    fetch("/api/screenshot")
      .then(function (r) {
        if (!r.ok) throw new Error("server returned " + r.status);
        width = Number(r.headers.get("X-Screenshot-Width"));
        height = Number(r.headers.get("X-Screenshot-Height"));
        return r.arrayBuffer();
      })
      .then(function (buffer) {
        if (!width || !height || buffer.byteLength < width * height * 2) {
          throw new Error("incomplete frame data");
        }
        var canvas = document.createElement("canvas");
        drawRgb565(canvas, new Uint16Array(buffer), width, height);
        byId("screenshot-preview").src = canvas.toDataURL("image/png");
        byId("screenshot-preview").hidden = false;
        canvas.toBlob(function (blob) {
          if (screenshotUrl) URL.revokeObjectURL(screenshotUrl);
          screenshotUrl = URL.createObjectURL(blob);
          byId("screenshot-save").href = screenshotUrl;
          byId("screenshot-save").hidden = false;
        }, "image/png");
      })
      .catch(function (e) {
        DevicePortal.toast("Capture failed: " + e.message, true);
      });
  }

  function toggle(id, url, label) {
    byId(id).addEventListener("change", function (e) {
      var enabled = e.target.checked;
      post(url, { enabled: enabled }, label + (enabled ? " on" : " off")).then(function (ok) {
        if (!ok) e.target.checked = !enabled;
      });
    });
  }

  function confirmPost(id, question, url, message) {
    byId(id).addEventListener("click", function () {
      if (confirm(question)) post(url, {}, message);
    });
  }

  /* Show the hero map with a dot at the live position, grey at the remembered position. */
  function showMap() {
    var hero = document.createElement("div");
    hero.className = "hero-map";
    DevicePortal.setHero(hero);
    var map = new maplibregl.Map({ container: hero, style: MAP_STYLE, center: position, zoom: 15 });
    var dot = document.createElement("div");
    marker = new maplibregl.Marker({ element: dot }).setLngLat(position).addTo(map);
    updateDot();
  }

  function updateDot() {
    marker.getElement().className = fix ? "hero-dot" : "hero-dot remembered";
    marker.setLngLat(position);
  }

  function showPosition(s) {
    if (!s.position) return;
    position = [s.lon, s.lat];
    fix = s.fix;
    if (marker) updateDot();
    else if (window.maplibregl) showMap();
  }

  var GNSS_ROWS = [
    ["Fix", "gnss-fix"],
    ["Satellites", "gnss-sats"],
    ["Latitude", "gnss-lat"],
    ["Longitude", "gnss-lon"],
    ["Altitude", "gnss-alt"],
    ["Speed", "gnss-speed"],
    ["Course", "gnss-course"],
    ["HDOP", "gnss-hdop"],
    ["VDOP", "gnss-vdop"],
    ["PDOP", "gnss-pdop"],
    ["GPS time", "gnss-time"],
    ["Fix age", "gnss-age"],
  ];

  function withUnit(value, unit) {
    return value === null ? "" : value + unit;
  }

  function dop(value, rating) {
    return value === null ? "" : value + " (" + rating + ")";
  }

  /* Show the GNSS card values; DevicePortal.setText shows "--" for empty values. */
  function showGnss(s) {
    var set = DevicePortal.setText;
    set("gnss-fix", s.fixType);
    set("gnss-sats", String(s.sats));
    set("gnss-lat", s.position ? s.lat.toFixed(6) : "");
    set("gnss-lon", s.position ? s.lon.toFixed(6) : "");
    set("gnss-alt", withUnit(s.alt, " m"));
    set("gnss-speed", withUnit(s.speed, " km/h"));
    set("gnss-course", s.course === null ? "" : s.course + "\u00b0 " + s.cardinal);
    set("gnss-hdop", dop(s.hdop, s.hdopRating));
    set("gnss-vdop", dop(s.vdop, s.vdopRating));
    set("gnss-pdop", dop(s.pdop, s.pdopRating));
    set("gnss-time", s.gpsTime && s.gpsTime + " UTC");
    set("gnss-age", s.fixAge && s.fixAge + (s.fix ? "" : " (cached)"));
  }

  var card = document.createElement("div");
  card.innerHTML =
    '<h2>GNSS</h2><dl class="info-rows">' +
    GNSS_ROWS.map(function (row) {
      return "<dt>" + row[0] + '</dt><dd id="' + row[1] + '">--</dd>';
    }).join("") +
    "</dl>";
  DevicePortal.addCard(card);

  function loadFromCdn(tag, attrs) {
    var el = document.createElement(tag);
    Object.assign(el, attrs, { crossOrigin: "anonymous" });
    document.head.appendChild(el);
    return el;
  }

  loadFromCdn("link", {
    rel: "stylesheet",
    href: MAPLIBRE + "css",
    integrity: "sha384-uTttxo/aOKbdE5RlD/SPzSDoDmNvGlUYPjONi2MN/b7c9HPSvW07OIuyP7uL6jxK",
  });
  loadFromCdn("script", {
    src: MAPLIBRE + "js",
    integrity: "sha384-5+cfbwT0iiub6VsQAdn6yz16nr6sDiQoHx6tm4O8OVYXHYOxcffFmCJBL0dgdvGp",
  }).onload = function () {
    if (position) showMap();
  };

  DevicePortal.registerTab({
    id: "gnss",
    label: "GNSS",
    access: "settings",
    html:
      '<form id="settings-form" autocomplete="off">' +
      '<div class="card">' +
      "<h2>MQTT</h2>" +
      '<label for="mqtt-host">Broker host</label>' +
      '<input type="text" id="mqtt-host" maxlength="128" placeholder="mqtt.example.com" />' +
      '<label for="mqtt-port">Port</label>' +
      '<input type="text" id="mqtt-port" inputmode="numeric" maxlength="5" placeholder="1883" />' +
      '<label for="mqtt-user">Username</label>' +
      '<input type="text" id="mqtt-user" maxlength="64" />' +
      '<label for="mqtt-pass">Password</label>' +
      '<input type="password" id="mqtt-pass" maxlength="64" />' +
      '<label for="mqtt-base">Topic base</label>' +
      '<input type="text" id="mqtt-base" maxlength="64" placeholder="gnsspot" />' +
      "</div>" +
      '<div class="card">' +
      "<h2>NMEA Stream</h2>" +
      '<label class="inline"><input type="checkbox" id="nmea-tcp" /> TCP server (port 10110)</label><br />' +
      '<label class="inline"><input type="checkbox" id="nmea-mdns" /> mDNS advertisement</label><br />' +
      '<label class="inline"><input type="checkbox" id="nmea-mqtt" /> MQTT raw stream</label>' +
      "</div>" +
      '<div class="card">' +
      "<h2>Config AP</h2>" +
      '<p class="hint">The TFT shows the AP password. Leave empty to keep it.</p>' +
      '<label for="ap-pass">AP password (8-16 characters)</label>' +
      '<input type="text" id="ap-pass" minlength="8" maxlength="16" />' +
      '<button type="submit" class="btn primary">Save Settings</button>' +
      "</div>" +
      "</form>" +
      '<div class="card">' +
      "<h2>System</h2>" +
      '<p class="hint">MQTT, NMEA and hostname changes apply after a reboot.</p>' +
      '<button type="button" id="btn-reboot" class="btn">Reboot</button> ' +
      '<button type="button" id="btn-reset" class="btn">Factory Reset</button>' +
      "</div>",
    init: function () {
      byId("settings-form").addEventListener("submit", saveSettings);
      confirmPost("btn-reboot", "Reboot GNSSpot?", "/api/reboot", "Rebooting...");
      confirmPost("btn-reset", "Factory reset? All settings will be erased!", "/api/reset", "Resetting...");
      loadSettings();
    },
  });

  DevicePortal.registerTab({
    id: "display",
    label: "Display",
    html:
      '<div class="card">' +
      "<h2>Screenshot</h2>" +
      '<img id="screenshot-preview" class="screenshot-preview" alt="TFT screenshot" hidden />' +
      '<button type="button" id="screenshot-capture" class="btn primary">Capture</button> ' +
      '<a id="screenshot-save" class="btn" download="gnsspot-screenshot.png" hidden>Save PNG</a>' +
      "</div>" +
      '<div class="card">' +
      "<h2>Screen</h2>" +
      '<label class="inline"><input type="checkbox" id="doxfree" /> Doxing-free screenshots</label><br />' +
      '<label class="inline"><input type="checkbox" id="apscreen" /> Show AP config screen</label>' +
      "</div>" +
      '<div class="card">' +
      "<h2>BIOS Boot Animation</h2>" +
      '<button type="button" id="btn-biosboot" class="btn">Play BIOS Boot</button>' +
      "</div>",
    init: function () {
      byId("screenshot-capture").addEventListener("click", capture);
      toggle("doxfree", "/api/doxfree", "Dox-free");
      toggle("apscreen", "/api/ap-screen", "AP screen");
      byId("btn-biosboot").addEventListener("click", function () {
        post("/api/biosboot", {}, "BIOS boot animation playing on TFT");
      });
    },
    state: function (s) {
      showPosition(s);
      showGnss(s);
      if (typeof s.doxFree === "boolean") byId("doxfree").checked = s.doxFree;
      if (typeof s.apScreen === "boolean") byId("apscreen").checked = s.apScreen;
    },
  });
})();
