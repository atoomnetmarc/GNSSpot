// GNSSpot Web UI — Vanilla JS
(function(){
'use strict';

const API = {
    config:   '/api/config',
    status:   '/api/status',
    reboot:   '/api/reboot',
    reset:    '/api/reset',
    ota:      '/api/ota',
    biosboot: '/api/biosboot'
};

// --- Toast ---
function toast(msg, isError) {
    var el = document.getElementById('toast');
    el.textContent = msg;
    el.className = 'toast' + (isError ? ' error' : '') + ' show';
    setTimeout(function(){ el.className = 'toast'; }, 3000);
}

// --- Tabs ---
document.querySelectorAll('.tab').forEach(function(btn){
    btn.addEventListener('click', function(){
        document.querySelectorAll('.tab').forEach(function(b){ b.classList.remove('active'); });
        document.querySelectorAll('.tab-content').forEach(function(s){ s.classList.remove('active'); });
        btn.classList.add('active');
        document.getElementById('tab-' + btn.dataset.tab).classList.add('active');
    });
});

// --- Password toggle ---
document.querySelectorAll('.pw-toggle').forEach(function(btn){
    btn.addEventListener('click', function(){
        var input = document.getElementById(btn.dataset.target);
        if (input.type === 'password') {
            input.type = 'text';
            btn.textContent = '🙈';
        } else {
            input.type = 'password';
            btn.textContent = '👁';
        }
    });
});

// --- Load config into form ---
function loadConfig() {
    fetch(API.config)
        .then(function(r){ return r.json(); })
        .then(function(cfg){
            setVal('cfg-wifi_ssid', cfg.wifi_ssid);
            setVal('cfg-wifi_password', cfg.wifi_password);
            setVal('cfg-mqtt_host', cfg.mqtt_host);
            setVal('cfg-mqtt_port', cfg.mqtt_port);
            setVal('cfg-mqtt_user', cfg.mqtt_user);
            setVal('cfg-mqtt_password', cfg.mqtt_password);
            setVal('cfg-mqtt_base', cfg.mqtt_base);
            setCheck('cfg-nmea_tcp', cfg.nmea_tcp);
            setCheck('cfg-nmea_mdns', cfg.nmea_mdns);
            setCheck('cfg-nmea_mqtt', cfg.nmea_mqtt);
            setVal('cfg-fallback_lat', cfg.fallback_lat || '');
            setVal('cfg-fallback_lon', cfg.fallback_lon || '');
            setVal('cfg-fallback_alt', cfg.fallback_alt || '');
            setVal('cfg-ap_password', cfg.ap_password);
        })
        .catch(function(e){ toast('Failed to load config', true); });
}

function setVal(id, val) {
    var el = document.getElementById(id);
    if (el) el.value = val !== undefined && val !== null ? val : '';
}

function setCheck(id, val) {
    var el = document.getElementById(id);
    if (el) el.checked = !!val;
}

// --- Save config ---
function saveConfig(section) {
    var body = {};
    body.wifi_ssid = document.getElementById('cfg-wifi_ssid').value;
    body.wifi_password = document.getElementById('cfg-wifi_password').value;
    body.mqtt_host = document.getElementById('cfg-mqtt_host').value;
    body.mqtt_port = Number(document.getElementById('cfg-mqtt_port').value) || 1883;
    body.mqtt_user = document.getElementById('cfg-mqtt_user').value;
    body.mqtt_password = document.getElementById('cfg-mqtt_password').value;
    body.mqtt_base = document.getElementById('cfg-mqtt_base').value;
    body.nmea_tcp = document.getElementById('cfg-nmea_tcp').checked;
    body.nmea_mdns = document.getElementById('cfg-nmea_mdns').checked;
    body.nmea_mqtt = document.getElementById('cfg-nmea_mqtt').checked;
    body.fallback_lat = Number(document.getElementById('cfg-fallback_lat').value) || 0;
    body.fallback_lon = Number(document.getElementById('cfg-fallback_lon').value) || 0;
    body.fallback_alt = Number(document.getElementById('cfg-fallback_alt').value) || 0;
    body.ap_password = document.getElementById('cfg-ap_password').value;

    fetch(API.config, {
        method: 'POST',
        headers: {'Content-Type': 'application/json'},
        body: JSON.stringify(body)
    })
    .then(function(r){ return r.json(); })
    .then(function(){
        toast('Settings saved');
    })
    .catch(function(e){ toast('Save failed', true); });
}

document.getElementById('btn-save-wifi').addEventListener('click', function(){ saveConfig('wifi'); });
document.getElementById('btn-save-mqtt').addEventListener('click', function(){ saveConfig('mqtt'); });
document.getElementById('btn-save-nmea').addEventListener('click', function(){ saveConfig('nmea'); });
document.getElementById('btn-save-system').addEventListener('click', function(){ saveConfig('system'); });

// Dox-free toggle — dedicated API call (volatile, not persisted)
function loadDoxFree() {
    fetch('/api/doxfree')
        .then(function(r){ return r.json(); })
        .then(function(d){ setCheck('cfg-doxfree', d.enabled); })
        .catch(function(){});
}

document.getElementById('cfg-doxfree').addEventListener('change', function() {
    var enabled = this.checked;
    fetch('/api/doxfree', {
        method: 'POST',
        headers: {'Content-Type': 'application/json'},
        body: JSON.stringify({enabled: enabled})
    })
    .then(function(){ toast('Dox-free ' + (enabled ? 'on' : 'off')); })
    .catch(function(){ toast('Dox-free toggle failed', true); });
});

// AP screen override toggle — dedicated API call (volatile, not persisted)
function loadAPScreen() {
    fetch('/api/ap-screen')
        .then(function(r){ return r.json(); })
        .then(function(d){ setCheck('cfg-apscreen', d.enabled); })
        .catch(function(){});
}

document.getElementById('cfg-apscreen').addEventListener('change', function() {
    var enabled = this.checked;
    fetch('/api/ap-screen', {
        method: 'POST',
        headers: {'Content-Type': 'application/json'},
        body: JSON.stringify({enabled: enabled})
    })
    .then(function(){ toast('AP screen ' + (enabled ? 'on' : 'off')); })
    .catch(function(){ toast('AP screen toggle failed', true); });
});

// --- Status poll ---
function pollStatus() {
    fetch(API.status)
        .then(function(r){ return r.json(); })
        .then(function(s){
            document.getElementById('version-display').textContent = s.version || '';
            document.getElementById('info-ip').textContent = s.ip || '--';
            document.getElementById('info-ip6').textContent = s.ip6 || '--';
            document.getElementById('info-rssi').textContent = s.rssi ? s.rssi + ' dBm' : '--';
            document.getElementById('info-state').textContent = s.ap_mode ? 'AP Mode' : (s.wifi_state === 2 ? 'Connected' : 'Disconnected');
            var dot = document.getElementById('status-dot');
            dot.className = 'status-dot ' + (s.wifi_state === 2 ? 'online' : 'offline');
            document.getElementById('ip-display').textContent = s.ip || '--';
        })
        .catch(function(){});
}
setInterval(pollStatus, 5000);
pollStatus();

// --- OTA Upload ---
document.getElementById('btn-ota').addEventListener('click', function(){
    var fileInput = document.getElementById('ota-file');
    var file = fileInput.files[0];
    if (!file) { toast('Select a firmware file', true); return; }

    var progress = document.getElementById('ota-progress');
    progress.style.display = 'block';
    progress.value = 0;

    var xhr = new XMLHttpRequest();
    xhr.open('POST', API.ota);

    xhr.upload.onprogress = function(e) {
        if (e.lengthComputable) {
            progress.value = (e.loaded / e.total) * 100;
        }
    };

    xhr.onload = function() {
        if (xhr.status === 200) {
            toast(xhr.responseText || 'Firmware upload success, rebooting...');
        } else {
            toast('Upload failed: ' + xhr.responseText, true);
            progress.style.display = 'none';
        }
    };

    xhr.onerror = function() {
        toast('Upload error', true);
        progress.style.display = 'none';
    };

    xhr.send(file);
});

// --- BIOS Boot Animation ---
document.getElementById('btn-biosboot').addEventListener('click', function(){
    fetch(API.biosboot, {method:'POST'})
        .then(function(){ toast('BIOS boot animation playing on TFT!'); })
        .catch(function(){ toast('BIOS boot trigger failed', true); });
});

// --- Reboot ---
document.getElementById('btn-reboot').addEventListener('click', function(){
    if (!confirm('Reboot GNSSpot?')) return;
    fetch(API.reboot, {method:'POST'}).then(function(){ toast('Rebooting...'); });
});

// --- Factory Reset ---
document.getElementById('btn-reset').addEventListener('click', function(){
    if (!confirm('Factory reset? All settings will be erased!')) return;
    fetch(API.reset, {method:'POST'}).then(function(){ toast('Resetting...'); });
});

// --- TFT Screenshot ---
var screenshotBlobUrl = null;

function rgb565ToCanvas(buffer) {
    var w = 320, h = 240;
    var pixels = new Uint16Array(buffer);
    var canvas = document.getElementById('screenshot-canvas');
    var ctx = canvas.getContext('2d');
    var imgData = ctx.createImageData(w, h);
    var data = imgData.data;

    for (var i = 0; i < w * h; i++) {
        // ILI9341 readRect returns bytes in big-endian order,
        // but Uint16Array interprets them as little-endian.
        var raw = pixels[i];
        var rgb = ((raw & 0xFF) << 8) | ((raw >> 8) & 0xFF);
        var offset = i * 4;
        data[offset]     = ((rgb >> 11) & 0x1F) << 3;   // R
        data[offset + 1] = ((rgb >> 5)  & 0x3F) << 2;   // G
        data[offset + 2] = (rgb & 0x1F) << 3;            // B
        data[offset + 3] = 255;                           // A
    }
    ctx.putImageData(imgData, 0, 0);
    return canvas;
}

// Capture button — fetch screenshot and show preview
document.getElementById('btn-capture').addEventListener('click', function() {
    var btn = this;
    var saveBtn = document.getElementById('btn-save');
    var preview = document.getElementById('screenshot-preview');
    var placeholder = document.getElementById('screenshot-placeholder');

    btn.disabled = true;
    btn.textContent = '⏳ Capturing...';

    fetch('/api/screenshot')
        .then(function(response) {
            if (!response.ok) throw new Error('Server returned ' + response.status);
            return response.arrayBuffer();
        })
        .then(function(buffer) {
            var expected = 320 * 240 * 2;
            if (buffer.byteLength < expected) {
                throw new Error('Incomplete data: ' + buffer.byteLength + ' / ' + expected + ' bytes');
            }

            var canvas = rgb565ToCanvas(buffer);

            // Show preview as PNG data URL
            var dataUrl = canvas.toDataURL('image/png');
            preview.src = dataUrl;
            preview.style.display = 'block';
            placeholder.style.display = 'none';

            // Pixel-perfect scaling: compensate for devicePixelRatio so each
            // source pixel maps to an integer number of device pixels.
            // Stays at 320 CSS px until enough room for the next whole multiple.
            var area = preview.parentElement;
            var dpr = window.devicePixelRatio || 1;
            var deviceW = (area.clientWidth - 2) * dpr; // 1px border each side
            var scale = Math.max(1, Math.floor(deviceW / 320));
            preview.style.width = ((scale * 320) / dpr) + 'px';

            // Revoke old blob URL and create new one for Save
            if (screenshotBlobUrl) URL.revokeObjectURL(screenshotBlobUrl);
            canvas.toBlob(function(blob) {
                screenshotBlobUrl = URL.createObjectURL(blob);
            }, 'image/png');

            saveBtn.disabled = false;
            btn.disabled = false;
            btn.textContent = '📸 Capture';
            toast('Screenshot captured');
        })
        .catch(function(e) {
            btn.disabled = false;
            btn.textContent = '📸 Capture';
            toast('Capture failed: ' + e.message, true);
        });
});

// Save button — download PNG
document.getElementById('btn-save').addEventListener('click', function() {
    if (!screenshotBlobUrl) return;

    var a = document.createElement('a');
    a.href = screenshotBlobUrl;
    a.download = 'gnsspot-screenshot.png';
    document.body.appendChild(a);
    a.click();
    document.body.removeChild(a);
    toast('Screenshot saved');
});

// Initial load
loadConfig();
loadDoxFree();
loadAPScreen();
})();
