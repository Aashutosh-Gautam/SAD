"use strict";

const $ = (selector) => document.querySelector(selector);
const escapeHtml = (value) => String(value ?? "").replace(/[&<>"']/g, (character) => ({
  "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#039;"
}[character]));

let componentChart = null;
let selectedProfile = "Gaming";

function showToast(message) {
  const toast = $("#toast");
  toast.textContent = message;
  toast.classList.add("show");
  window.setTimeout(() => toast.classList.remove("show"), 2400);
}

async function api(path, options) {
  const response = await fetch(path, options);
  const body = await response.json().catch(() => ({ error: "Invalid server response" }));
  if (!response.ok) throw new Error(body.error || "Request failed");
  return body;
}

function animateScore(target) {
  const node = $("#mainScore");
  const from = Number(node.dataset.value || 0);
  const started = performance.now();
  const duration = 700;
  node.dataset.value = target;

  function frame(now) {
    const progress = Math.min((now - started) / duration, 1);
    const eased = 1 - Math.pow(1 - progress, 3);
    node.textContent = String(Math.round(from + (target - from) * eased));
    if (progress < 1) requestAnimationFrame(frame);
  }
  requestAnimationFrame(frame);

  const degrees = target * 3.6;
  $("#scoreRing").style.background =
    `conic-gradient(${target >= 75 ? "#56c59c" : target >= 55 ? "#5d82ef" : "#e5a85c"} ${degrees}deg, #263650 ${degrees}deg)`;
}

function renderComponentChart(scores) {
  if (!window.Chart) return;
  if (componentChart) componentChart.destroy();
  componentChart = new Chart($("#componentChart"), {
    type: "bar",
    data: {
      labels: ["CPU", "RAM", "GPU", "Storage"],
      datasets: [{
        data: [scores.cpu, scores.ram, scores.gpu, scores.storage],
        backgroundColor: ["#5d82ef", "#56c59c", "#58c7d9", "#e5a85c"],
        borderRadius: 7,
        maxBarThickness: 44
      }]
    },
    options: {
      indexAxis: "y",
      responsive: true,
      maintainAspectRatio: false,
      animation: { duration: 850 },
      scales: {
        x: { beginAtZero: true, max: 100, grid: { color: "#263650" }, ticks: { color: "#98a8bf" } },
        y: { grid: { display: false }, ticks: { color: "#edf4ff", font: { weight: "700" } } }
      },
      plugins: {
        legend: { display: false },
        tooltip: { callbacks: { label: (context) => `${context.raw} / 100` } }
      }
    }
  });
}

function rawRecord(record) {
  const raw = record.raw_json;
  if (raw && typeof raw === "object") return raw;
  if (typeof raw === "string") {
    try { return JSON.parse(raw); } catch (_) { return {}; }
  }
  return {};
}

function renderScan(record) {
  const raw = rawRecord(record);
  const scores = raw.scores || { cpu: 0, ram: 0, gpu: 0, storage: 0 };

  $("#scoreTitle").textContent = `${record.profile} profile`;
  animateScore(record.score);
  $("#healthBadge").textContent =
    record.score >= 75 ? "Excellent" : record.score >= 55 ? "Balanced" : "Upgrade";
  $("#pcName").textContent = record.pc_name || "This PC";
  $("#osVersion").textContent = record.os_version || raw.os_version || "Windows";

  $("#cpuValue").textContent = record.cpu_model || "Unknown CPU";
  $("#cpuCores").textContent =
    `${record.cpu_cores || raw.cpu_cores || 0} cores · ${raw.cpu_threads || 0} threads`;
  $("#gpuValue").textContent = record.gpu_model || "Unknown GPU";
  $("#gpuVram").textContent =
    raw.gpu_vram_gb ? `${Number(raw.gpu_vram_gb).toFixed(1)} GB VRAM` : "VRAM unavailable";
  $("#ramValue").textContent =
    `${Number(record.ram_gb || raw.ram_gb || 0).toFixed(1)} GB`;
  $("#ramAvailable").textContent =
    raw.ram_available_gb ? `${Number(raw.ram_available_gb).toFixed(1)} GB available` : "Available memory";
  $("#diskValue").textContent =
    `${Number(record.disk_total_gb || raw.disk_total_gb || 0).toFixed(0)} GB total`;
  $("#diskFree").textContent =
    `${Number(record.disk_free_gb || raw.disk_free_gb || 0).toFixed(0)} GB free`;

  renderComponentChart(scores);
}

async function runScan() {
  const button = $("#scanButton");
  button.disabled = true;
  button.classList.add("loading");
  try {
    const record = await api("/api/scan", {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify({ profile: selectedProfile })
    });
    renderScan(record);
    await loadLeaderboard();
    showToast("Hardware scan complete");
  } catch (error) {
    showToast(error.message);
  } finally {
    button.disabled = false;
    button.classList.remove("loading");
  }
}

async function loadLeaderboard() {
  try {
    const entries = await api(
      `/api/leaderboard?profile=${encodeURIComponent(selectedProfile)}`
    );
    const body = $("#leaderboardBody");
    if (!entries.length) {
      body.innerHTML =
        '<tr><td colspan="8" class="empty-row">No scans saved for this profile.</td></tr>';
      return;
    }
    body.innerHTML = entries.map((record, index) => `
      <tr data-id="${record.id}">
        <td><span class="rank">#${index + 1}</span></td>
        <td><strong>${escapeHtml(record.pc_name)}</strong></td>
        <td>${escapeHtml(record.profile)}</td>
        <td>${escapeHtml(record.cpu_model)}</td>
        <td>${escapeHtml(record.gpu_model)}</td>
        <td>${Number(record.ram_gb).toFixed(1)} GB</td>
        <td><span class="score-cell">${record.score}</span></td>
        <td>${escapeHtml(record.created_at)}</td>
      </tr>
    `).join("");
  } catch (error) {
    showToast(error.message);
  }
}

async function openScanModal(id) {
  const modal = $("#historyModal");
  modal.classList.add("open");
  modal.setAttribute("aria-hidden", "false");
  $("#historyContent").innerHTML = "<p>Loading scan record...</p>";

  try {
    const record = await api(`/api/scan/${encodeURIComponent(id)}`);
    const history = await api("/api/history");
    const related = history
      .filter((item) => item.pc_name === record.pc_name && item.profile === record.profile)
      .slice(0, 5);
    const raw = rawRecord(record);
    $("#historyTitle").textContent = `${record.pc_name} — scan #${record.id}`;
    $("#historyContent").innerHTML = `
      <div class="record-grid">
        <div class="record-item"><small>Profile</small><strong>${escapeHtml(record.profile)}</strong></div>
        <div class="record-item"><small>Score</small><strong>${record.score} / 100</strong></div>
        <div class="record-item"><small>CPU</small><strong>${escapeHtml(record.cpu_model)}</strong></div>
        <div class="record-item"><small>Cores</small><strong>${record.cpu_cores}</strong></div>
        <div class="record-item"><small>GPU</small><strong>${escapeHtml(record.gpu_model)}</strong></div>
        <div class="record-item"><small>RAM</small><strong>${Number(record.ram_gb).toFixed(1)} GB</strong></div>
        <div class="record-item"><small>System drive</small><strong>${Number(record.disk_free_gb).toFixed(0)} GB free</strong></div>
        <div class="record-item"><small>OS</small><strong>${escapeHtml(record.os_version || raw.os_version)}</strong></div>
      </div>
      <div class="history-list">
        <div class="history-item">
          <strong>Component breakdown</strong>
          <small>CPU ${raw.scores?.cpu ?? 0} · RAM ${raw.scores?.ram ?? 0} · GPU ${raw.scores?.gpu ?? 0} · Storage ${raw.scores?.storage ?? 0}</small>
        </div>
        ${related.map((item) => `
          <div class="history-item" data-history-id="${item.id}">
            <strong>Score ${item.score} / 100</strong>
            <small>${escapeHtml(item.created_at)} · Scan #${item.id}</small>
          </div>
        `).join("")}
      </div>
    `;
  } catch (error) {
    $("#historyContent").innerHTML = `<p>${escapeHtml(error.message)}</p>`;
  }
}

$("#profileSelect").addEventListener("change", (event) => {
  selectedProfile = event.target.value;
  loadLeaderboard();
});
$("#scanButton").addEventListener("click", runScan);
$("#refreshLeaderboard").addEventListener("click", loadLeaderboard);
$("#leaderboardBody").addEventListener("click", (event) => {
  const row = event.target.closest("tr[data-id]");
  if (row) openScanModal(row.dataset.id);
});

function closeModal() {
  $("#historyModal").classList.remove("open");
  $("#historyModal").setAttribute("aria-hidden", "true");
}
$("#closeModal").addEventListener("click", closeModal);
$(".modal-backdrop").addEventListener("click", closeModal);
window.addEventListener("keydown", (event) => {
  if (event.key === "Escape") closeModal();
});

async function initialize() {
  try {
    await api("/api/health");
  } catch (error) {
    showToast(error.message);
  }
  await loadLeaderboard();
}

initialize();
