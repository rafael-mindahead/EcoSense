import { syncClockIfNeeded } from "./api.js";

const items = [
    ["dashboard", "Dashboard"],
    ["historico", "Histórico"],
    ["performance", "Performance"],
    ["logs", "Logs"],
    ["alertas", "Alertas"],
    ["dispositivos", "Dispositivos"],
    ["controle", "Controle"],
    ["configuracoes", "Configurações"],
    ["sobre", "Sobre"],
    ["changelog", "Changelog"]
];

function renderNavigation() {
    const menu = document.querySelector(".menu");
    if (!menu) return;

    const current = location.pathname === "/"
        ? "dashboard"
        : location.pathname.replace(/^\/+|\/+$/g, "");

    menu.innerHTML = items.map(([route, label]) => {
        const active = current === route ? " active" : "";
        return '<a href="/' + route + '" class="menu-item' + active + '">' +
            label + '</a>';
    }).join("");
}

if (document.readyState === "loading") {
    document.addEventListener("DOMContentLoaded", renderNavigation);
} else {
    renderNavigation();
}

// Sem internet (modo AP) o ESP nao sincroniza via NTP; usa o horario do
// navegador para que logs e historico tenham data/hora reais.
syncClockIfNeeded();
