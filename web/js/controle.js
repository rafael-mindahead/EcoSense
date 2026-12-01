import "./navigation.js";
import {
    controlFan,
    controlExhaust,
    getActuators,
    setActuatorMode,
    saveActuatorLimits
} from "./api.js";

const LIMIT_FIELDS = [
    "fan_temp_on",
    "fan_temp_off",
    "exhaust_humidity_on",
    "exhaust_humidity_off",
    "exhaust_aqi_on",
    "exhaust_aqi_off"
];

let limitsLoaded = false;

function showText(id, value) {
    const element = document.getElementById(id);
    if (element) element.textContent = value;
}

function formatDuration(seconds) {
    const h = Math.floor(seconds / 3600);
    const m = Math.floor((seconds % 3600) / 60);
    const s = seconds % 60;
    return (h ? h + "h " : "") + (h || m ? m + "min " : "") + s + "s";
}

function renderChannel(name, channel) {
    showText(name + "-state", channel.on ? "Ligado" : "Desligado");
    showText(
        name + "-details",
        "GPIO " + channel.gpio + " = " + channel.gpio_level +
        " | acionamentos: " + channel.switch_count +
        " | tempo ligado: " + formatDuration(channel.on_time_s) +
        " | última origem: " + channel.last_source
    );
}

function render(status) {
    const auto = status.mode === "auto";
    showText("actuator-mode", auto ? "Automático" : "Manual");

    renderChannel("fan", status.fan);
    renderChannel("exhaust", status.exhaust);

    // Em modo automático, os botões manuais ficam desabilitados.
    document.querySelectorAll("button[data-actuator][data-command]").forEach(button => {
        button.disabled = auto;
        button.title = auto ? "Desative o modo automático para comandar manualmente" : "";
    });

    if (!limitsLoaded && status.limits) {
        LIMIT_FIELDS.forEach(field => {
            const input = document.getElementById(field);
            if (input) input.value = status.limits[field];
        });
        limitsLoaded = true;
    }
}

async function refreshStates() {
    try {
        render(await getActuators());
    } catch {
        showText("message", "Não foi possível consultar o ESP32.");
    }
}

async function sendCommand(actuator, command, button) {
    const buttons = document.querySelectorAll("button[data-actuator][data-command]");
    buttons.forEach(item => item.disabled = true);
    const oldText = button.textContent;
    button.textContent = "Enviando...";

    try {
        if (actuator === "fan") {
            await controlFan(1, command);
        } else {
            await controlExhaust(1, command);
        }
        showText("message", "Comando executado pelo ESP32 (GPIO acionado).");
    } catch (error) {
        showText("message", "Falha no comando: " + error.message);
    } finally {
        button.textContent = oldText;
        await refreshStates();
    }
}

async function changeMode(mode) {
    try {
        render(await setActuatorMode(mode));
        showText("message", "Modo " + (mode === "auto" ? "automático" : "manual") + " salvo no ESP32.");
    } catch (error) {
        showText("message", "Falha ao alterar modo: " + error.message);
    }
}

document.addEventListener("DOMContentLoaded", () => {
    document.querySelectorAll("button[data-actuator][data-command]").forEach(button => {
        button.addEventListener("click", () =>
            sendCommand(button.dataset.actuator, button.dataset.command, button)
        );
    });

    document.querySelectorAll("button[data-mode]").forEach(button => {
        button.addEventListener("click", () => changeMode(button.dataset.mode));
    });

    document.getElementById("limits-form")?.addEventListener("submit", async event => {
        event.preventDefault();
        const values = {};
        LIMIT_FIELDS.forEach(field => {
            values[field] = document.getElementById(field).value;
        });
        try {
            render(await saveActuatorLimits(values));
            showText("message", "Limites salvos na NVS do ESP32.");
        } catch (error) {
            showText("message", "Limites inválidos: " + error.message);
        }
    });

    refreshStates();
    setInterval(refreshStates, 3000);
});
