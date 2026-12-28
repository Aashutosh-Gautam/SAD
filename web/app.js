const API = "";
let chartInstance = null;
let currentPayload = null;
let currentProfile = "balanced";

const $ = (selector) => document.querySelector(selector);
const escapeHtml = (value) => String(value ?? "").replace(/[&<>"']/g, (c) => ({
  "&":"&amp;","<":"&lt;",">":"&gt;",'"':"&quot;","'":"&#039;"
}[c]));

function toast(message) {
  const node = $("#toast");
  node.textContent = message;
  node.classList.add("show");
  setTimeout(() => node.classList.remove("show"), 2400);
}

async function api(path, options) {
  const response = await fetch(API + path, options);
  if (!response.ok) throw new Error((await response.json().catch(() => ({error:"Request failed"}))).error);
  return response.json();
}

async function checkHealth() {
  try {
    const health = await api("/api/health");
    $("#systemStatus").textContent = health.admin ? "Admin active" : "Limited access";
    document.querySelector(".status-dot").style.background = health.admin ? "#4ac3a3" : "#ef9c54";
  } catch {
    $("#systemStatus").textContent = "Server offline";
  }
}

function animateNumber(node, target) {
  const from = Number(node.dataset.value || 0);
  const start = performance.now();
  const duration = 700;
  node.dataset.value = target;
  function tick(now) {
    const progress = Math.min((now - start) / duration, 1);
    const value = Math.round(from + (target - from) * (1 - Math.pow(1 - progress, 3)));
    node.textContent = value;
    if (progress < 1) requestAnimationFrame(tick);
  }
  requestAnimationFrame(tick);
}

function renderComponents(scores) {
  const labels = [
    ["CPU","cpu","cpu.svg"],["GPU","gpu","gpu.svg"],
    ["RAM","ram","ram.svg"],["Storage","storage","ssd.svg"]
  ];
  $("#componentBars").innerHTML = labels.map(([name,key,icon]) => `
    <div class="component-row">
      <img src="assets/${icon}" alt="">
      <div><label><span>${name}</span><span>${scores[key].toFixed(0)}%</span></label><div class="bar"><i data-score="${scores[key]}"></i></div></div>
      <strong>${scores[key].toFixed(0)}</strong>
    </div>`).join("");
  requestAnimationFrame(() => document.querySelectorAll(".component-row .bar i").forEach((bar) =>
    bar.style.width = bar.dataset.score + "%"
  ));

  if (window.Chart) {
    $("#componentChart").style.display = "block";
    $("#componentBars").style.display = "none";
    if (chartInstance) chartInstance.destroy();
    chartInstance = new Chart($("#componentChart"), {
      type:"bar",
      data:{
        labels:["CPU","GPU","RAM","Storage"],
        datasets:[{data:[scores.cpu,scores.gpu,scores.ram,scores.storage],
          backgroundColor:["#517ee5","#58b7b7","#74b88a","#efb06a"],borderRadius:6,maxBarThickness:42}]
      },
      options:{
        indexAxis:"y",responsive:true,maintainAspectRatio:false,animation:{duration:850},
        scales:{x:{beginAtZero:true,max:100,grid:{color:"#edf1f7"},ticks:{color:"#8e99a9"}},
                y:{grid:{display:false},ticks:{color:"#59677a",font:{weight:"700"}}}},
        plugins:{legend:{display:false},tooltip:{callbacks:{label:(ctx)=>`${ctx.raw.toFixed(0)} / 100`}}}
      }
    });
  } else {
    $("#componentChart").style.display = "none";
    $("#componentBars").style.display = "grid";
  }
}

function renderPayload(payload) {
  currentPayload = payload;
  const scores = payload.scores;
  $("#fitTitle").textContent = payload.profile.replace("_"," / ");
  $("#fitDescription").textContent = payload.profile_description;
  $("#fitBadge").textContent = scores.overall >= 75 ? "Excellent" : scores.overall >= 55 ? "Good" : "Needs upgrade";
  $("#fitLabel").textContent = scores.overall >= 75 ? "Strong profile" : scores.overall >= 55 ? "Balanced setup" : "Upgrade recommended";

  const degrees = scores.overall * 3.6;
  $("#fitDonut").style.background = `conic-gradient(#3d73ea ${degrees}deg,#edf1f7 ${degrees}deg)`;
  animateNumber($("#overallScore"), scores.overall);

  renderComponents(scores);

  const bottleGrid = $("#bottleneckGrid");
  if (!payload.bottlenecks.length) {
    bottleGrid.innerHTML = `<article class="bottleneck-card low"><img src="assets/warning.svg" alt=""><div><h3>No major mismatch found</h3><p>Your main components are reasonably balanced.</p></div></article>`;
  } else {
    bottleGrid.innerHTML = payload.bottlenecks.map((item, i) =>
      `<article class="bottleneck-card ${escapeHtml(item.severity)}" style="animation-delay:${i * 70}ms">
        <img src="assets/warning.svg" alt=""><div><h3>${escapeHtml(item.title)}</h3><p>${escapeHtml(item.detail)}</p></div>
      </article>`).join("");
  }

  $("#upgradeGrid").innerHTML = payload.upgrades.map((tier,i) =>
    `<article class="upgrade-card ${i === 1 ? "featured" : ""}" style="animation-delay:${i * 80}ms">
      <h3>${escapeHtml(tier.name)}</h3>
      <strong>रू ${Number(tier.budget_npr).toLocaleString("en-IN")}</strong>
      <small>${escapeHtml(tier.label)} · budget target</small>
      <a href="${escapeHtml(tier.affiliate_url)}" target="_blank" rel="noopener noreferrer"
         title="${escapeHtml(tier.affiliate_disclaimer)}">View prototype options</a>
    </article>`).join("");
}

async function rescan() {
  const button = $("#rescanBtn");
  button.disabled = true;
  button.classList.add("loading");
  try {
    const payload = await api("/api/scan", {
      method:"POST",
      headers:{ "Content-Type":"application/json" },
      body:JSON.stringify({profile:currentProfile})
    });
    renderPayload(payload);
    toast(payload.admin ? "Hardware scan complete" : "Scan complete · admin mode not detected");
  } catch (error) {
    toast(error.message);
  } finally {
    button.disabled = false;
    button.classList.remove("loading");
  }
}

async function loadLeaderboard() {
  try {
    const data = await api(`/api/leaderboard?profile=${encodeURIComponent(currentProfile)}`);
    $("#leaderboardCount").textContent = `${data.entries.length} PC${data.entries.length === 1 ? "" : "s"}`;
    $("#leaderboardBody").innerHTML = data.entries.length ? data.entries.map((row) => `
      <tr>
        <td><span class="rank">#${row.rank}</span></td>
        <td><strong>${escapeHtml(row.pc_name)}</strong></td>
        <td>${escapeHtml(row.cpu_name)}</td><td>${escapeHtml(row.gpu_name)}</td>
        <td>${escapeHtml(row.ram_summary)}</td><td>${escapeHtml(row.storage_summary)}</td>
        <td><strong>${Number(row.overall_score).toFixed(1)}</strong></td>
        <td><button class="history-btn" data-uuid="${escapeHtml(row.hardware_uuid)}">View</button></td>
      </tr>`).join("") :
      `<tr><td colspan="8" style="text-align:center;color:#738096;padding:30px">No PCs scanned for this profile yet.</td></tr>`;
  } catch (error) {
    $("#leaderboardBody").innerHTML = `<tr><td colspan="8">${escapeHtml(error.message)}</td></tr>`;
  }
}

async function openHistory(uuid) {
  const drawer = $("#historyDrawer");
  drawer.classList.add("open");
  drawer.setAttribute("aria-hidden","false");
  $("#historyContent").innerHTML = "<p>Loading history...</p>";
  try {
    const data = await api(`/api/history?uuid=${encodeURIComponent(uuid)}&profile=${encodeURIComponent(currentProfile)}`);
    $("#historyContent").innerHTML = data.entries.length ? data.entries.map((item) =>
      `<article class="history-item"><strong>Revision ${item.revision} · ${Number(item.overall_score).toFixed(1)} score</strong>
       <small>${escapeHtml(item.recorded_at)}</small><p>${escapeHtml(item.cpu_name)}<br>${escapeHtml(item.gpu_name)}<br>${escapeHtml(item.ram_summary)} · ${escapeHtml(item.storage_summary)}</p>
       </article>`).join("") :
      "<p>No archived revisions yet. A revision is added when hardware changes.</p>";
  } catch (error) {
    $("#historyContent").innerHTML = `<p>${escapeHtml(error.message)}</p>`;
  }
}

document.querySelectorAll(".nav-item").forEach((button) => button.addEventListener("click", () => {
  document.querySelectorAll(".nav-item").forEach((item) => item.classList.remove("active"));
  button.classList.add("active");
  const view = button.dataset.view;
  $("#overviewView").classList.toggle("hidden", view !== "overview");
  $("#leaderboardView").classList.toggle("hidden", view !== "leaderboard");
  if (view === "leaderboard") loadLeaderboard();
}));

$("#profileSelect").addEventListener("change",(event) => {
  currentProfile = event.target.value;
  $("#fitTitle").textContent = currentProfile.replace("_"," / ");
  if (!$("#leaderboardView").classList.contains("hidden")) loadLeaderboard();
});
$("#rescanBtn").addEventListener("click", rescan);
$("#closeDrawer").addEventListener("click", () => {
  $("#historyDrawer").classList.remove("open");
  $("#historyDrawer").setAttribute("aria-hidden","true");
});
$("#leaderboardBody").addEventListener("click",(event) => {
  const button = event.target.closest(".history-btn");
  if (button) openHistory(button.dataset.uuid);
});

checkHealth();
