import "./navigation.js";
import { getLogsText, getLogStats, clearLogs } from "./api.js";

async function loadStats() {
    const target = document.getElementById("logs-stats");
    try {
        const stats = await getLogStats();
        target.textContent =
            stats.entries + " registro(s), " +
            (stats.bytes / 1024).toFixed(1) + " KB de " +
            (stats.max_bytes / 1024).toFixed(0) + " KB em " + stats.storage +
            ". Persistem após reinício, queda de energia e OTA.";
    } catch {
        /* mantem texto padrao */
    }
}

async function loadLogs() {
    const target = document.getElementById("logs-content");
    try {
        const logs = await getLogsText();
        target.textContent = logs || "Nenhum log persistido ainda.";
    } catch (error) {
        target.textContent = "Falha ao carregar logs: " + error.message;
    }
    loadStats();
}

async function clearAll() {
    const password = prompt("Senha administrativa para limpar os logs:");
    if (!password) return;
    try {
        await clearLogs(password);
        await loadLogs();
    } catch (error) {
        alert("Falha ao limpar: " + error.message);
    }
}

document.addEventListener("DOMContentLoaded", () => {
    document.getElementById("logs-refresh")?.addEventListener("click", loadLogs);
    document.getElementById("logs-clear")?.addEventListener("click", clearAll);
    loadLogs();
});
