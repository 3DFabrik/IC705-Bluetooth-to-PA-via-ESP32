#ifndef WEB_UI_H
#define WEB_UI_H

#include <Arduino.h>

static const char INDEX_HTML[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html lang="de">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>IC-705 → XPA125B</title>
<style>
:root{
  --bg:#0d1117;--card:#161b22;--card2:#0b1220;--border:#30363d;
  --text:#e6edf3;--muted:#8b949e;--accent:#2f81f7;--ok:#2ea043;
  --warn:#d29922;--orange:#f0883e;--err:#f85149;--maroon:#780000;
}
*{box-sizing:border-box}
body{margin:0;padding:12px;background:var(--bg);color:var(--text);
  font-family:system-ui,-apple-system,Segoe UI,Roboto,sans-serif;font-size:14px}
.wrap{max-width:860px;margin:0 auto;display:grid;gap:12px}
header{background:var(--maroon);border:1px solid #fff3;border-radius:10px;
  padding:10px 14px;display:flex;flex-wrap:wrap;align-items:center;gap:8px;justify-content:space-between}
.brand{font-size:18px;font-weight:700;color:#ffe000;letter-spacing:.4px}
.pills{display:flex;flex-wrap:wrap;gap:6px;align-items:center}
.pill{padding:4px 10px;border-radius:999px;font-size:12px;font-weight:700;
  background:#0006;border:1px solid #fff3;color:#fff}
.pill.ok{background:#124420;border-color:#2ea043;color:#56d364}
.pill.off{background:#30363d;color:#d0d7de}
.pill.ap{background:#0b3b5a;border-color:#58a6ff;color:#79c0ff}
.pill.warn{background:#4d3800;border-color:#d29922;color:#f2cc60}
.pill.tx{background:#8a1212;border-color:#f85149;color:#fff}
.pill.rx{background:#124420;border-color:#2ea043;color:#56d364}
.card{background:var(--card);border:1px solid var(--border);border-radius:10px;padding:14px}
.card h2{margin:0 0 10px;font-size:15px;color:#fff;display:flex;justify-content:space-between;align-items:center}
.sub{font-size:12px;color:var(--muted);font-weight:400}

/* TFT Display Mirror */
.tft{background:#000;border:2px solid #444;border-radius:10px;padding:10px;display:grid;gap:8px}
.tft-top{background:#780000;border:1px solid #fff;border-radius:6px;padding:6px 10px;
  display:flex;align-items:center;justify-content:space-between;font-weight:700;font-size:16px}
.tft-top .ic{color:#ffe000}
.tft-top .bt{color:#00ff00}
.tft-top .bt.off{color:#fff}
.tft-top .pwr{font-variant-numeric:tabular-nums}
.tft-freq{background:#0000d8;border-radius:6px;padding:10px;text-align:center;
  font-size:clamp(28px,6vw,44px);font-weight:700;color:#fff;
  font-variant-numeric:tabular-nums;letter-spacing:1px}
.tft-grid{display:grid;grid-template-columns:1.2fr 1fr .7fr;gap:8px}
.tft-box{border:1px solid #fff;border-radius:6px;background:#000;padding:8px;
  display:flex;flex-direction:column;align-items:center;justify-content:center;min-height:74px}
.tft-band{font-size:clamp(26px,5vw,34px);font-weight:700;color:#ffe000}
.tft-mode{font-size:20px;font-weight:700;color:#ffe000;line-height:1.25}
.tft-fil{font-size:16px;font-weight:700;color:#ffe000}
.tft-ptt{border-radius:10px;border:none;min-height:74px;display:flex;flex-direction:column;
  align-items:center;justify-content:center;font-weight:700;font-size:12px;gap:2px}
.tft-ptt.rx{background:#00e000;color:#000}
.tft-ptt.tx{background:#e00000;color:#fff}
.tft-offline{padding:16px;text-align:center;color:#fff;font-size:15px;line-height:1.5}
.meta{display:grid;grid-template-columns:repeat(auto-fit,minmax(145px,1fr));gap:8px;margin-top:10px}
.kv{background:var(--card2);border:1px solid var(--border);border-radius:6px;padding:8px 10px}
.kv .k{font-size:11px;color:var(--muted);text-transform:uppercase;letter-spacing:.3px}
.kv .v{font-size:14px;font-weight:600;margin-top:2px;font-variant-numeric:tabular-nums}

/* Correction Table */
.tbl-wrap{overflow-x:auto}
table{width:100%;border-collapse:collapse;font-variant-numeric:tabular-nums}
th,td{padding:6px 8px;border-bottom:1px solid var(--border);text-align:right}
th:first-child,td:first-child{text-align:left}
th{font-size:12px;color:var(--muted);font-weight:600}
tr.active{background:#1f6feb26}
tr.active td:first-child{color:#ffe000;font-weight:700}
input[type=number],input[type=text],input[type=password],select{
  background:#0d1117;color:var(--text);border:1px solid var(--border);border-radius:6px;
  padding:6px 8px;font-size:14px
}
input[type=number]{width:88px;text-align:right}
.btns{display:flex;flex-wrap:wrap;gap:8px;margin-top:12px}
button{background:var(--accent);color:#fff;border:none;border-radius:6px;
  padding:8px 14px;font-size:14px;font-weight:600;cursor:pointer}
button:hover{filter:brightness(1.1)}
button.sec{background:#21262d;border:1px solid var(--border);color:var(--text)}

/* WiFi form */
.form-grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(220px,1fr));gap:10px}
label{display:flex;flex-direction:column;gap:4px;font-size:12px;color:var(--muted)}
.hint{font-size:12px;color:var(--muted);margin-top:10px;line-height:1.5}
.toast{position:fixed;bottom:14px;left:50%;transform:translateX(-50%);
  background:#1f6feb;color:#fff;padding:8px 16px;border-radius:8px;font-weight:600;
  box-shadow:0 6px 20px #0009;opacity:0;pointer-events:none;transition:opacity .2s;z-index:99}
.toast.show{opacity:1}
.toast.err{background:var(--err)}
.toast.warn{background:var(--warn);color:#000}
</style>
</head>
<body>
<div class="wrap">
  <header>
    <div class="brand">IC-705 &rarr; XPA125B</div>
    <div class="pills">
      <span class="pill off" id="pillBt">BT: --</span>
      <span class="pill rx" id="pillPtt">RX</span>
      <span class="pill ap" id="pillWifi">WLAN: --</span>
    </div>
  </header>

  <section class="card">
    <h2>Live-Display <span class="sub" id="btName">ESP32-XPA125B</span></h2>
    <div class="tft">
      <div class="tft-top">
        <span class="ic">IC705</span>
        <span class="bt off" id="tBt">OFFLINE</span>
        <span class="pwr" id="tPwr">0.0W</span>
      </div>
      <div id="tftOnline">
        <div class="tft-freq" id="tFreq">---.----- MHz</div>
        <div class="tft-grid" style="margin-top:8px">
          <div class="tft-box"><span class="tft-band" id="tBand">Out</span></div>
          <div class="tft-box">
            <span class="tft-mode" id="tMode">NDEF</span>
            <span class="tft-fil" id="tFil">NDEF</span>
          </div>
          <div class="tft-ptt rx" id="tPtt">
            <span id="tPttIcon"></span>
            <span id="tPttTxt">RX</span>
          </div>
        </div>
      </div>
      <div id="tftOffline" class="tft-offline">
        Please pair your ICOM IC-705 via Bluetooth !<br>
        <span class="sub">Ger&auml;tename: <b id="btName2">ESP32-XPA125B</b></span>
      </div>
    </div>

    <div class="meta">
      <div class="kv"><div class="k">Bandspannung (Basis)</div><div class="v" id="mBase">0 mV</div></div>
      <div class="kv"><div class="k">Korrekturfaktor</div><div class="v" id="mCorr">0 mV</div></div>
      <div class="kv"><div class="k">Zielspannung</div><div class="v" id="mTarget">0 mV</div></div>
      <div class="kv"><div class="k">DAC (GPIO 27)</div><div class="v" id="mDac">0 / 1023</div></div>
      <div class="kv"><div class="k">PTT-Zweig</div><div class="v" id="mPath">&mdash;</div></div>
      <div class="kv"><div class="k">Coax-Relais (GPIO 25)</div><div class="v" id="mRelais">LOW (HF)</div></div>
    </div>
  </section>

  <section class="card">
    <h2>Bandspannungskorrektur <span class="sub">XPA125B / Micro PA50 (NVS-gespeichert)</span></h2>
    <div class="tbl-wrap">
      <table>
        <thead>
          <tr><th>Band</th><th>Basis (mV)</th><th>Korrektur (mV)</th><th>Ziel (mV)</th><th>DAC</th></tr>
        </thead>
        <tbody id="corrBody"></tbody>
      </table>
    </div>
    <div class="btns">
      <button id="btnSaveCorr">Speichern &amp; anwenden</button>
      <button class="sec" id="btnResetCorr">Standardwerte (DL1BZ)</button>
    </div>
    <div class="hint">
      &Auml;nderungen gelten sofort f&uuml;r das aktuelle Band (nur im RX-Betrieb, im TX wird bis zum n&auml;chsten Bandwechsel/RX gewartet).
      Bereich: &minus;500 bis +500&nbsp;mV. Formel: <code>DAC = Ziel_mV &times; 1024 / 3300</code> (begrenzt auf 0&ndash;1023).
    </div>
  </section>

  <section class="card">
    <h2>WLAN-Einstellungen <span class="sub" id="wifiIpInfo">--</span></h2>
    <div class="form-grid">
      <label>Betriebsart
        <select id="wMode">
          <option value="ap">Access Point (AP)</option>
          <option value="sta">Heimnetzwerk (STA)</option>
          <option value="off">Aus (nur per TTGO-Taste wieder ein)</option>
        </select>
      </label>
      <label>AP-SSID
        <input type="text" id="wApSsid" maxlength="32" placeholder="ESP32-XPA125B">
      </label>
      <label>AP-Passwort (leer = unver&auml;ndert, min. 8 Zeichen)
        <input type="password" id="wApPass" maxlength="63" placeholder="unver&auml;ndert lassen">
      </label>
      <label>Heimnetz-SSID (STA)
        <input type="text" id="wStaSsid" maxlength="32" placeholder="MeinWLAN">
      </label>
      <label>Heimnetz-Passwort (leer = unver&auml;ndert)
        <input type="password" id="wStaPass" maxlength="63" placeholder="unver&auml;ndert lassen">
      </label>
    </div>
    <div class="btns">
      <button id="btnSaveWifi">WLAN speichern &amp; anwenden</button>
    </div>
    <div class="hint">
      <b>TTGO-Tasten:</b><br>
      &bull; Obere Taste (<b>GPIO 35</b>): kurz = Seiten Hauptanzeige &rarr; WLAN &rarr; Bluetooth &nbsp;|&nbsp; lang (1,5&nbsp;s) = Wechsel <b>AP &harr; STA</b><br>
      &bull; Untere Taste (<b>GPIO 0</b>): auf der Bluetooth-Seite kurz = neu pairen &nbsp;|&nbsp; lang (1,5&nbsp;s) = <b>WLAN EIN/AUS</b><br>
      Falls im STA-Modus keine Verbindung zustande kommt, f&auml;llt der TTGO automatisch in den AP-Modus zur&uuml;ck.
    </div>
  </section>
</div>
<div class="toast" id="toast"></div>

<script>
const SVG_RX = '<svg width="26" height="26" viewBox="0 0 28 28"><rect x="3" y="8" width="8" height="12" fill="#000"/><polygon points="11,8 22,2 22,26 11,20" fill="#000"/></svg>';
const SVG_TX = '<svg width="26" height="26" viewBox="0 0 28 28"><line x1="14" y1="3" x2="14" y2="25" stroke="#fff" stroke-width="2.5"/><polyline points="4,4 14,12 24,4" fill="none" stroke="#fff" stroke-width="2.5"/></svg>';

let corrLoaded = false;
let wifiLoaded = false;
let activeBandIdx = -1;

function toast(msg, kind='') {
  const t = document.getElementById('toast');
  t.textContent = msg;
  t.className = 'toast show' + (kind ? ' ' + kind : '');
  clearTimeout(window._tt);
  window._tt = setTimeout(() => t.className = 'toast', 3000);
}

function calcTarget(base, corr) {
  return Math.max(0, Math.min(3300, base + corr));
}
function calcDac(mv) {
  return Math.max(0, Math.min(1023, Math.floor(mv * 1024 / 3300)));
}

function renderCorrTable(names, bases, corrs) {
  const body = document.getElementById('corrBody');
  body.innerHTML = '';
  for (let i = 0; i < bases.length; i++) {
    const tr = document.createElement('tr');
    tr.dataset.band = i;
    const tgt = calcTarget(bases[i], corrs[i]);
    tr.innerHTML =
      '<td>' + names[i].trim() + '</td>' +
      '<td>' + bases[i] + '</td>' +
      '<td><input type="number" min="-500" max="500" step="1" data-idx="' + i + '" value="' + corrs[i] + '"></td>' +
      '<td class="cTgt">' + tgt + '</td>' +
      '<td class="cDac">' + calcDac(tgt) + '</td>';
    const inp = tr.querySelector('input');
    inp.addEventListener('input', () => {
      let c = parseInt(inp.value, 10);
      if (isNaN(c)) c = 0;
      c = Math.max(-500, Math.min(500, c));
      const tv = calcTarget(bases[i], c);
      tr.querySelector('.cTgt').textContent = tv;
      tr.querySelector('.cDac').textContent = calcDac(tv);
    });
    body.appendChild(tr);
  }
  highlightActiveBand();
}

function highlightActiveBand() {
  document.querySelectorAll('#corrBody tr').forEach(tr => {
    tr.classList.toggle('active', parseInt(tr.dataset.band, 10) === activeBandIdx);
  });
}

function updateUI(d) {
  document.getElementById('btName').textContent = d.btName;
  document.getElementById('btName2').textContent = d.btName;

  const btOnline = d.radioState === 'R_ON';
  const pillBt = document.getElementById('pillBt');
  pillBt.textContent = btOnline ? 'BT CAT' : 'BT: OFFLINE';
  pillBt.className = 'pill ' + (btOnline ? 'ok' : 'off');

  const tBt = document.getElementById('tBt');
  tBt.textContent = btOnline ? 'BT CAT' : 'OFFLINE';
  tBt.className = 'bt' + (btOnline ? '' : ' off');

  document.getElementById('tftOnline').style.display = btOnline ? 'block' : 'none';
  document.getElementById('tftOffline').style.display = btOnline ? 'none' : 'block';

  const pwrEl = document.getElementById('tPwr');
  const pwrW = Math.floor((d.txPowerRaw * 100) / 255) * 0.1;
  pwrEl.textContent = pwrW.toFixed(1) + 'W';
  pwrEl.style.color = d.txPowerRaw > 128 ? '#ff8c00' : (d.txPowerRaw > 101 ? '#ffe000' : '#ffffff');

  const freqMHz = d.freqHz > 0 ? (d.freqHz / 1000000).toFixed(5) + ' MHz' : '---.----- MHz';
  document.getElementById('tFreq').textContent = freqMHz;
  document.getElementById('tBand').textContent = d.bandName.trim();
  document.getElementById('tMode').textContent = d.mode.trim();
  document.getElementById('tFil').textContent = d.filter.trim();

  const isTx = d.tx === 1;
  const pillPtt = document.getElementById('pillPtt');
  pillPtt.textContent = isTx ? 'TX' : 'RX';
  pillPtt.className = 'pill ' + (isTx ? 'tx' : 'rx');
  const tPtt = document.getElementById('tPtt');
  tPtt.className = 'tft-ptt ' + (isTx ? 'tx' : 'rx');
  document.getElementById('tPttIcon').innerHTML = isTx ? SVG_TX : SVG_RX;
  document.getElementById('tPttTxt').textContent = isTx ? 'TX' : 'RX';

  document.getElementById('mBase').textContent = d.baseMv + ' mV';
  document.getElementById('mCorr').textContent = (d.corrMv >= 0 ? '+' : '') + d.corrMv + ' mV';
  document.getElementById('mTarget').textContent = d.targetMv + ' mV';
  document.getElementById('mDac').textContent = d.dac + ' / 1023';
  const paths = [];
  if (d.hfEn) paths.push('HF');
  if (d.vhfEn) paths.push('VHF');
  if (d.uhfEn) paths.push('UHF');
  document.getElementById('mPath').textContent = paths.length ? paths.join('+') : '—';
  document.getElementById('mRelais').textContent = d.relais ? 'HIGH (VHF/UHF)' : 'LOW (HF)';

  activeBandIdx = d.bandIdx;
  highlightActiveBand();

  const pw = document.getElementById('pillWifi');
  const wLabel = d.wifiActiveMode === 'sta' ? ('STA ' + d.ip) :
                 d.wifiActiveMode === 'ap' ? ('AP ' + d.ip + (d.staFallback ? ' (Fallback)' : '')) : 'AUS';
  pw.textContent = wLabel;
  pw.className = 'pill ' + (d.wifiActiveMode === 'sta' ? 'ok' : (d.staFallback ? 'warn' : 'ap'));
  document.getElementById('wifiIpInfo').textContent =
    (d.activeSsid ? d.activeSsid + ' · ' : '') + d.ip + ' · http://xpa125b.local';

  if (!corrLoaded && d.baseVoltages && d.corrFacts) {
    renderCorrTable(d.bandNames, d.baseVoltages, d.corrFacts);
    corrLoaded = true;
  }
  if (!wifiLoaded) {
    document.getElementById('wMode').value = d.wifiConfigMode;
    document.getElementById('wApSsid').value = d.apSsid;
    document.getElementById('wStaSsid').value = d.staSsid;
    document.getElementById('wApPass').placeholder = d.apPassSet ? 'gesetzt (leer = unverändert)' : 'offen (min. 8 Zeichen zum Setzen)';
    document.getElementById('wStaPass').placeholder = d.staPassSet ? 'gesetzt (leer = unverändert)' : 'Passwort eingeben';
    wifiLoaded = true;
  }
}

async function poll() {
  try {
    const r = await fetch('/api/status', {cache: 'no-store'});
    if (!r.ok) return;
    const d = await r.json();
    updateUI(d);
  } catch (e) {}
}

document.getElementById('btnSaveCorr').addEventListener('click', async () => {
  const vals = [];
  document.querySelectorAll('#corrBody input').forEach(inp => {
    let v = parseInt(inp.value, 10);
    if (isNaN(v)) v = 0;
    vals.push(Math.max(-500, Math.min(500, v)));
  });
  try {
    const r = await fetch('/api/corrections', {
      method: 'POST',
      headers: {'Content-Type': 'application/json'},
      body: JSON.stringify({corr: vals})
    });
    const res = await r.json();
    if (!r.ok) { toast(res.error || 'Fehler beim Speichern', 'err'); return; }
    corrLoaded = false;
    if (res.deferredTx) {
      toast('Gespeichert! Anwendung auf DAC nach TX-Ende.', 'warn');
    } else {
      toast('Korrekturwerte gespeichert & angewendet.');
    }
    poll();
  } catch (e) { toast('Verbindungsfehler', 'err'); }
});

document.getElementById('btnResetCorr').addEventListener('click', async () => {
  if (!confirm('Alle Bandspannungskorrekturen auf Standardwerte (DL1BZ) zurücksetzen?')) return;
  try {
    const r = await fetch('/api/corrections/reset', {method: 'POST'});
    if (!r.ok) { toast('Fehler beim Zurücksetzen', 'err'); return; }
    corrLoaded = false;
    toast('Standardwerte wiederhergestellt.');
    poll();
  } catch (e) { toast('Verbindungsfehler', 'err'); }
});

document.getElementById('btnSaveWifi').addEventListener('click', async () => {
  const payload = {
    mode: document.getElementById('wMode').value,
    apSsid: document.getElementById('wApSsid').value.trim(),
    apPass: document.getElementById('wApPass').value,
    staSsid: document.getElementById('wStaSsid').value.trim(),
    staPass: document.getElementById('wStaPass').value
  };
  if (payload.mode === 'sta' && !payload.staSsid) {
    toast('Bitte Heimnetz-SSID angeben.', 'err'); return;
  }
  if (payload.apPass.length > 0 && payload.apPass.length < 8) {
    toast('AP-Passwort muss mindestens 8 Zeichen haben (oder leer).', 'err'); return;
  }
  try {
    const r = await fetch('/api/wifi', {
      method: 'POST',
      headers: {'Content-Type': 'application/json'},
      body: JSON.stringify(payload)
    });
    const res = await r.json();
    if (!r.ok) { toast(res.error || 'Fehler', 'err'); return; }
    document.getElementById('wApPass').value = '';
    document.getElementById('wStaPass').value = '';
    wifiLoaded = false;
    toast(res.message || 'WLAN-Einstellungen werden angewendet...', 'warn');
  } catch (e) { toast('Verbindungsfehler', 'err'); }
});

poll();
setInterval(poll, 700);
</script>
</body>
</html>
)rawliteral";

#endif // WEB_UI_H
