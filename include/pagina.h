// Pagina HTML do dashboard, gravada na memoria flash do ESP32.
// O navegador carrega esta pagina uma vez e depois busca /dados a cada 5 s.
#pragma once

const char PAGINA_HTML[] PROGMEM = R"rawliteral(
<!doctype html>
<html lang="pt-BR">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Condicoes Ambientais</title>
<style>
  :root { --bg:#f4f5f7; --card:#fff; --txt:#1d2330; --sub:#6b7280; --t:#e4572e; --u:#2e86de; --grade:#e5e7eb; }
  @media (prefers-color-scheme: dark) {
    :root { --bg:#111418; --card:#1b2027; --txt:#e8eaed; --sub:#9aa3ae; --grade:#2a313a; }
  }
  * { box-sizing:border-box; }
  body { margin:0; padding:16px; font-family:system-ui,sans-serif; background:var(--bg); color:var(--txt); }
  main { max-width:720px; margin:0 auto; }
  h1 { font-size:1.3rem; margin:0 0 4px; }
  .status { color:var(--sub); font-size:.85rem; margin-bottom:8px; }
  .aviso { display:none; padding:10px 12px; border-radius:8px; margin-bottom:12px; font-size:.9rem; background:#fff3cd; color:#664d03; }
  .aviso.erro { background:#f8d7da; color:#842029; }
  .cards { display:grid; grid-template-columns:1fr 1fr; gap:12px; margin-bottom:12px; }
  .card { background:var(--card); border-radius:12px; padding:16px; }
  .rotulo { color:var(--sub); font-size:.85rem; }
  .valor { font-size:2.4rem; font-weight:600; margin:4px 0; }
  .minmax { color:var(--sub); font-size:.8rem; }
  #temp { color:var(--t); }  #umid { color:var(--u); }
  svg { width:100%; height:180px; display:block; }
  .legenda { display:flex; gap:16px; font-size:.8rem; color:var(--sub); margin-top:6px; }
  .legenda span::before { content:""; display:inline-block; width:10px; height:3px; margin-right:6px; vertical-align:middle; background:currentColor; }
</style>
</head>
<body>
<main>
  <h1>Condições Ambientais</h1>
  <div class="status" id="status">conectando...</div>
  <div class="aviso" id="aviso"></div>

  <div class="cards">
    <div class="card">
      <div class="rotulo">Temperatura</div>
      <div class="valor" id="temp">--</div>
      <div class="minmax" id="tminmax"></div>
    </div>
    <div class="card">
      <div class="rotulo">Umidade</div>
      <div class="valor" id="umid">--</div>
      <div class="minmax" id="uminmax"></div>
    </div>
  </div>

  <div class="card">
    <div class="rotulo">Últimos 10 minutos</div>
    <svg id="grafico" viewBox="0 0 600 180" preserveAspectRatio="none"></svg>
    <div class="legenda">
      <span style="color:var(--t)">Temperatura (°C)</span>
      <span style="color:var(--u)">Umidade (%)</span>
    </div>
  </div>
</main>

<script>
// Desenha uma linha no SVG ajustando os valores na altura disponivel.
function linha(valores, cor) {
  if (valores.length < 2) return "";
  const min = Math.min(...valores) - 1, max = Math.max(...valores) + 1;
  const pontos = valores.map((v, i) => {
    const x = i / (valores.length - 1) * 600;
    const y = 170 - (v - min) / (max - min) * 160;
    return x.toFixed(1) + "," + y.toFixed(1);
  }).join(" ");
  return '<polyline fill="none" stroke="' + cor + '" stroke-width="2.5" points="' + pontos + '"/>';
}

function minMax(v, unid) {
  if (!v.length) return "";
  return "mín " + Math.min(...v).toFixed(1) + unid + " · máx " + Math.max(...v).toFixed(1) + unid;
}

// Avisos de qualidade enviados pelo ESP32 no campo "q"
const AVISOS = {
  fora_faixa:  ["Fora da faixa do sensor (0–50 °C, 20–90 %): leitura pouco confiável.", false],
  condensacao: ["Possível condensação no sensor: umidade não confiável até secar.", false],
  erro_sensor: ["Sensor não responde: verifique as ligações.", true]
};

function mostrarAviso(q) {
  const el = document.getElementById("aviso");
  const a = AVISOS[q];
  el.style.display = a ? "block" : "none";
  if (a) { el.textContent = a[0]; el.className = a[1] ? "aviso erro" : "aviso"; }
}

async function atualizar() {
  try {
    const r = await fetch("/dados");
    const d = await r.json();
    const t = d.hist.map(p => p[1]), u = d.hist.map(p => p[2]);
    mostrarAviso(d.q);

    document.getElementById("temp").textContent = d.ok ? d.t.toFixed(1) + " °C" : "erro";
    document.getElementById("umid").textContent = d.ok ? d.u.toFixed(0) + " %" : "erro";
    document.getElementById("tminmax").textContent = minMax(t, "°");
    document.getElementById("uminmax").textContent = minMax(u, "%");

    const css = getComputedStyle(document.documentElement);
    let grade = "";
    for (let y = 10; y <= 170; y += 40) grade += '<line x1="0" x2="600" y1="' + y + '" y2="' + y + '" stroke="' + css.getPropertyValue("--grade") + '"/>';
    document.getElementById("grafico").innerHTML = grade + linha(t, css.getPropertyValue("--t")) + linha(u, css.getPropertyValue("--u"));

    document.getElementById("status").textContent = "atualizado às " + new Date().toLocaleTimeString("pt-BR") + " · ligado há " + Math.floor(d.s / 60) + " min";
  } catch (e) {
    document.getElementById("status").textContent = "sem conexão com o ESP32";
  }
}

atualizar();
setInterval(atualizar, 5000);
</script>
</body>
</html>
)rawliteral";
