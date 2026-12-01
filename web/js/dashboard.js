import "./navigation.js";

import {
    getApiHealth,
    getLatestMeasurement,
    getMeasurements,
    getDevices,
    getAlerts,
    controlFan,
    controlExhaust,
    getStatus
} from "./api.js";

let currentDeviceId = 1;
let measurements = [];
let previousLuminosity = null;
let previousLuminositySampleUptime = null;
let luminosityChangeText =
    "Aguardando próxima leitura para comparar";

function showText(id, value) {
    const element = document.getElementById(id);

    if (element) {
        element.textContent = value;
    }
}

function formatDate(value) {
    if (!value) {
        return "--";
    }

    const date = new Date(value);

    return Number.isNaN(date.getTime())
        ? value
        : date.toLocaleString("pt-BR", {
            dateStyle: "short",
            timeStyle: "short"
        });
}

function updateLuminosityChange(value, sampleUptime) {
    const uptime = Number(sampleUptime);
    const hasUptime = Number.isFinite(uptime);

    if (!Number.isFinite(value)) {
        luminosityChangeText =
            "Sem dados para calcular a variação";
        showText("luminosity-change", luminosityChangeText);
        return;
    }

    const sameSample =
        previousLuminosity !== null &&
        (
            hasUptime
                ? uptime === previousLuminositySampleUptime
                : value === previousLuminosity
        );

    if (sameSample) {
        showText("luminosity-change", luminosityChangeText);
        return;
    }

    if (previousLuminosity === null) {
        luminosityChangeText =
            "Aguardando próxima leitura para comparar";
    } else {
        const difference = value - previousLuminosity;
        luminosityChangeText = difference === 0
            ? "Sem variação desde a leitura anterior (0 ADC)"
            : `Variação desde a leitura anterior: ${difference > 0 ? "+" : ""}${difference.toFixed(0)} ADC`;
    }

    previousLuminosity = value;
    previousLuminositySampleUptime = hasUptime
        ? uptime
        : null;

    showText("luminosity-change", luminosityChangeText);
}

async function loadApiStatus() {
    const status = document.querySelector(".system-status");
    const dot = document.querySelector(".status-dot");

    if (!status) {
        return;
    }

    try {
        const health = await getApiHealth();
        const online = health.status === "online";

        status.querySelector("strong").textContent = online
            ? "ESP32 Online"
            : "ESP32 Iniciando";

        status.querySelector("small").textContent = online
            ? "Servidor embarcado conectado"
            : "Aguardando conexão do dispositivo";

        if (dot) {
            dot.style.background = online
                ? "#46a56e"
                : "#d8a12b";
        }
    } catch {
        status.querySelector("strong").textContent =
            "ESP32 Offline";

        status.querySelector("small").textContent =
            "Sem resposta do dispositivo";

        if (dot) {
            dot.style.background = "#b74b4b";
        }
    }
}

async function loadLatestMeasurement() {
    try {
        const measurement = await getLatestMeasurement();

        const temperature = Number(measurement.temperature);
        const humidity = Number(measurement.humidity);
        const luminosity = Number(measurement.luminosity);

        const dhtValid =
            measurement.dht_valid !== false &&
            Number.isFinite(temperature) &&
            Number.isFinite(humidity);

        showText(
            "temperature",
            dhtValid
                ? `${temperature.toFixed(1)} °C`
                : "N/A — DHT22 inválido"
        );

        showText(
            "humidity",
            dhtValid
                ? `${humidity.toFixed(1)} %`
                : "N/A — DHT22 inválido"
        );

        showText(
            "luminosity",
            Number.isFinite(luminosity)
                ? `${luminosity.toFixed(0)} ADC`
                : "N/A"
        );
        updateLuminosityChange(
            luminosity,
            measurement.uptime_ms
        );

        showText(
            "last-update",
            formatDate(measurement.created_at)
        );
    } catch {
        showText("temperature", "Sem conexão");
        showText("humidity", "Sem conexão");
        showText("luminosity", "Sem conexão");
        showText("luminosity-change", "Sem conexão com o sensor");

        showText(
            "last-update",
            "Não foi possível consultar o ESP32."
        );
    }
}

async function loadDevices() {
    try {
        const devices = await getDevices();
        const device = devices[0];

        if (!device) {
            showText("device-name", "Nenhum dispositivo");
            showText("device-status", "Indisponível");
            return;
        }

        currentDeviceId = Number(device.id || 1);

        showText("device-name", device.name);
        showText("device-status", device.status);
        showText(
            "device-code",
            `Código: ${device.device_code}`
        );

        showText("device-panel-name", device.name);
        showText(
            "device-panel-status",
            `Status: ${device.status}`
        );

        showText(
            "device-last-seen",
            `Última comunicação: ${formatDate(device.last_seen)}`
        );
    } catch {
        showText("device-name", "EcoSense ESP32");
        showText("device-status", "Sem conexão");

        showText(
            "device-last-seen",
            "Última comunicação: indisponível"
        );
    }
}

async function loadAlerts() {
    const container = document.getElementById("alerts-list");

    try {
        const alerts = await getAlerts();

        showText("active-alerts", alerts.length);
        showText("alert-count", alerts.length);

        if (!container) {
            return;
        }

        container.innerHTML = "";

        if (!alerts.length) {
            const message = document.createElement("p");
            message.className = "empty-message";
            message.textContent =
                "Nenhum warning ou erro persistido.";

            container.appendChild(message);
            return;
        }

        alerts.slice(-3).reverse().forEach(alert => {
            const item = document.createElement("div");
            item.className = "alert-item";

            const title = document.createElement("strong");
            title.textContent = alert.level || "Alerta";

            const body = document.createElement("p");
            body.textContent =
                alert.message || "Evento registrado";

            const date = document.createElement("small");
            date.textContent =
                formatDate(alert.created_at);

            item.append(title, body, date);
            container.appendChild(item);
        });
    } catch {
        showText("active-alerts", "--");
        showText("alert-count", "--");

        if (container) {
            container.innerHTML = "";

            const message = document.createElement("p");
            message.className = "empty-message";
            message.textContent =
                "Não foi possível consultar os logs.";

            container.appendChild(message);
        }
    }
}

function drawChart(metric) {
    const canvas = document.getElementById("sensor-chart");

    if (!canvas) {
        return;
    }

    const ratio = window.devicePixelRatio || 1;
    const width = Math.max(canvas.clientWidth, 320);
    const height = Math.max(canvas.clientHeight, 260);

    canvas.width = width * ratio;
    canvas.height = height * ratio;

    const ctx = canvas.getContext("2d");

    ctx.setTransform(ratio, 0, 0, ratio, 0, 0);
    ctx.clearRect(0, 0, width, height);

    const valid = measurements
        .map(item => ({
            // Number(null) e 0: leitura invalida nao pode virar zero no grafico.
            value: item[metric] == null ? NaN : Number(item[metric]),
            date: item.created_at
                ? new Date(item.created_at)
                : null
        }))
        .filter(item => Number.isFinite(item.value));

    if (!valid.length) {
        ctx.fillStyle = "#68736d";
        ctx.font = "14px sans-serif";
        ctx.textAlign = "left";

        ctx.fillText(
            "Sem histórico disponível",
            48,
            32
        );

        return;
    }

    const units = {
        temperature: "°C",
        humidity: "%",
        luminosity: "ADC"
    };

    const unit = units[metric] || "";
    const values = valid.map(item => item.value);

    const minValue = Math.min(...values);
    const maxValue = Math.max(...values);
    const spread = maxValue - minValue;

    const padding = {
        left: 58,
        right: 16,
        top: 24,
        bottom: 42
    };

    const plotWidth =
        width - padding.left - padding.right;

    const plotHeight =
        height - padding.top - padding.bottom;

    const adjustment = Math.max(
        Math.abs(minValue) * 0.05,
        1
    );

    const min = spread === 0
        ? minValue - adjustment
        : minValue - spread * 0.12;

    const max = spread === 0
        ? maxValue + adjustment
        : maxValue + spread * 0.12;

    const range = max - min;

    const y = value =>
        padding.top +
        plotHeight -
        ((value - min) / range) * plotHeight;

    const x = index =>
        padding.left +
        index *
        (plotWidth / Math.max(valid.length - 1, 1));

    ctx.font = "11px sans-serif";
    ctx.textAlign = "right";
    ctx.textBaseline = "middle";
    ctx.strokeStyle = "#e4e9e5";
    ctx.fillStyle = "#68736d";

    for (let tick = 0; tick <= 4; tick++) {
        const value = max - (range * tick) / 4;

        const positionY =
            padding.top + (plotHeight * tick) / 4;

        ctx.beginPath();
        ctx.moveTo(padding.left, positionY);
        ctx.lineTo(width - padding.right, positionY);
        ctx.stroke();

        const decimals =
            metric === "luminosity" ? 0 : 1;

        const label =
            value.toFixed(decimals) +
            (unit && metric !== "luminosity"
                ? ` ${unit}`
                : "");

        ctx.fillText(
            label,
            padding.left - 8,
            positionY
        );
    }

    ctx.strokeStyle = "#2f6f4f";
    ctx.lineWidth = 2;
    ctx.beginPath();

    valid.forEach((item, index) => {
        if (index === 0) {
            ctx.moveTo(x(index), y(item.value));
        } else {
            ctx.lineTo(x(index), y(item.value));
        }
    });

    ctx.stroke();

    valid.forEach((item, index) => {
        ctx.beginPath();
        ctx.fillStyle = "#2f6f4f";

        ctx.arc(
            x(index),
            y(item.value),
            3,
            0,
            Math.PI * 2
        );

        ctx.fill();

        if (
            valid.length <= 10 ||
            index === valid.length - 1
        ) {
            ctx.fillStyle = "#34443a";
            ctx.font = "10px sans-serif";
            ctx.textAlign = "center";
            ctx.textBaseline = "bottom";

            const decimals =
                metric === "luminosity" ? 0 : 1;

            ctx.fillText(
                item.value.toFixed(decimals),
                x(index),
                y(item.value) - 5
            );
        }
    });

    ctx.fillStyle = "#68736d";
    ctx.font = "10px sans-serif";
    ctx.textBaseline = "top";
    ctx.textAlign = "left";

    const firstDate = valid[0].date;

    if (
        firstDate &&
        !Number.isNaN(firstDate.getTime())
    ) {
        ctx.fillText(
            firstDate.toLocaleTimeString("pt-BR", {
                hour: "2-digit",
                minute: "2-digit"
            }),
            padding.left,
            height - padding.bottom + 12
        );
    }

    const lastDate = valid[valid.length - 1].date;

    if (
        lastDate &&
        !Number.isNaN(lastDate.getTime())
    ) {
        ctx.textAlign = "right";

        ctx.fillText(
            lastDate.toLocaleTimeString("pt-BR", {
                hour: "2-digit",
                minute: "2-digit"
            }),
            width - padding.right,
            height - padding.bottom + 12
        );
    }
}

function showChartError() {
    const canvas = document.getElementById("sensor-chart");

    if (!canvas) {
        return;
    }

    const ratio = window.devicePixelRatio || 1;
    const width = canvas.width / ratio;
    const height = canvas.height / ratio;
    const ctx = canvas.getContext("2d");

    ctx.setTransform(ratio, 0, 0, ratio, 0, 0);
    ctx.clearRect(0, 0, width, height);

    ctx.fillStyle = "#b74b4b";
    ctx.font = "14px sans-serif";
    ctx.textAlign = "left";

    ctx.fillText(
        "Erro ao carregar o histórico. Verifique o ESP32.",
        16,
        28
    );
}

async function loadDashboardChart() {
    const metric =
        document.getElementById("chart-filter")?.value ||
        "temperature";

    try {
        measurements = await getMeasurements(100);
        drawChart(metric);
    } catch {
        measurements = [];
        drawChart(metric);
        showChartError();
    }
}

// Estado real lido do ESP32 (inclui o modo automatico e o MQTT).
async function loadActuatorStatus() {
    try {
        const status = await getStatus();
        const suffix = status.actuator_mode === "auto" ? " (auto)" : "";
        showText("fan-status", (status.fan_on ? "Ligado" : "Desligado") + suffix);
        showText("exhaust-status", (status.exhaust_on ? "Ligado" : "Desligado") + suffix);
    } catch {
        showText("fan-status", "Sem conexão");
        showText("exhaust-status", "Sem conexão");
    }
}

async function sendActuatorCommand(
    actuator,
    command,
    button
) {
    const buttons = actuator === "fan"
        ? [
            document.getElementById("fan-on"),
            document.getElementById("fan-off")
        ]
        : [
            document.getElementById("exhaust-on"),
            document.getElementById("exhaust-off")
        ];

    buttons.forEach(item => {
        if (item) {
            item.disabled = true;
        }
    });

    const oldText = button?.textContent;

    if (button) {
        button.textContent = "Enviando...";
    }

    try {
        if (actuator === "fan") {
            await controlFan(currentDeviceId, command);
        } else {
            await controlExhaust(
                currentDeviceId,
                command
            );
        }
    } catch (error) {
        alert(
            "Não foi possível enviar o comando: " +
            error.message
        );
    } finally {
        buttons.forEach(item => {
            if (item) {
                item.disabled = false;
            }
        });

        if (button) {
            button.textContent = oldText;
        }

        await loadActuatorStatus();
    }
}

function setupActuatorButtons() {
    [
        ["fan-on", "fan", "ON"],
        ["fan-off", "fan", "OFF"],
        ["exhaust-on", "exhaust", "ON"],
        ["exhaust-off", "exhaust", "OFF"]
    ].forEach(([id, actuator, command]) => {
        document
            .getElementById(id)
            ?.addEventListener("click", event => {
                sendActuatorCommand(
                    actuator,
                    command,
                    event.currentTarget
                );
            });
    });
}

async function refreshDashboard() {
    await Promise.allSettled([
        loadApiStatus(),
        loadLatestMeasurement(),
        loadDevices(),
        loadAlerts(),
        loadDashboardChart(),
        loadActuatorStatus()
    ]);
}

document.addEventListener("DOMContentLoaded", async () => {
    setupActuatorButtons();

    document
        .getElementById("chart-filter")
        ?.addEventListener("change", event => {
            drawChart(event.target.value);
        });

    await refreshDashboard();

    setInterval(refreshDashboard, 5000);
});
