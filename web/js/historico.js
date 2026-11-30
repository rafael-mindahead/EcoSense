import "./navigation.js";
import { getMeasurements, getDevices } from "./api.js";

let measurements = [];
let devices = [];

const fmt = value => {
    if (!value) return "--";
    const date = new Date(value);
    return Number.isNaN(date.getTime())
        ? value
        : date.toLocaleString("pt-BR", {
            dateStyle: "short",
            timeStyle: "short"
        });
};

const num = (value, decimals = 1) =>
    Number.isFinite(Number(value)) ? Number(value).toFixed(decimals) : "--";

function drawSeries(canvasId, series) {
    const canvas = document.getElementById(canvasId);
    if (!canvas) return;

    const ratio = window.devicePixelRatio || 1;
    const width = Math.max(canvas.clientWidth, 320);
    const height = Math.max(canvas.clientHeight, 260);
    canvas.width = width * ratio;
    canvas.height = height * ratio;

    const ctx = canvas.getContext("2d");
    ctx.setTransform(ratio, 0, 0, ratio, 0, 0);
    ctx.clearRect(0, 0, width, height);

    if (!series.some(item => item.values.some(Number.isFinite))) {
        ctx.fillStyle = "#68736d";
        ctx.font = "14px sans-serif";
        ctx.fillText("Sem histórico disponível", 48, 32);
        return;
    }

    const padding = { left: 58, right: series.length > 1 ? 58 : 18, top: 28, bottom: 42 };
    const plotWidth = width - padding.left - padding.right;
    const plotHeight = height - padding.top - padding.bottom;
    const maxLength = Math.max(...series.map(item => item.values.length));
    const tones = ["#2f6f4f", "#397da1", "#bd8b17"];

    // Grid and time labels use sample positions, while each sensor keeps its own scale.
    ctx.strokeStyle = "#e4e9e5";
    ctx.fillStyle = "#68736d";
    ctx.font = "10px sans-serif";
    for (let tick = 0; tick <= 4; tick++) {
        const py = padding.top + plotHeight * tick / 4;
        ctx.beginPath();
        ctx.moveTo(padding.left, py);
        ctx.lineTo(width - padding.right, py);
        ctx.stroke();
    }

    series.forEach((item, seriesIndex) => {
        const values = item.values.filter(Number.isFinite);
        if (!values.length) return;
        const minValue = Math.min(...values);
        const maxValue = Math.max(...values);
        const spread = maxValue - minValue;
        const min = spread === 0 ? minValue - Math.max(Math.abs(minValue) * 0.05, 1) : minValue - spread * 0.12;
        const max = spread === 0 ? maxValue + Math.max(Math.abs(maxValue) * 0.05, 1) : maxValue + spread * 0.12;
        const range = max - min;
        const y = value => padding.top + plotHeight - ((value - min) / range) * plotHeight;
        const x = index => padding.left + index * (plotWidth / Math.max(maxLength - 1, 1));
        ctx.strokeStyle = tones[seriesIndex % tones.length];
        ctx.lineWidth = 2;
        ctx.beginPath();

        item.values.forEach((value, index) => {
            if (!Number.isFinite(value)) return;
            if (index === 0 || !Number.isFinite(item.values[index - 1])) ctx.moveTo(x(index), y(value));
            else ctx.lineTo(x(index), y(value));
        });
        ctx.stroke();

        // Numeric scale for each sensor; humidity uses the right axis in the combined chart.
        ctx.fillStyle = tones[seriesIndex % tones.length];
        ctx.font = "10px sans-serif";
        ctx.textBaseline = "middle";
        ctx.textAlign = seriesIndex === 1 && series.length > 1 ? "left" : "right";
        for (let tick = 0; tick <= 4; tick++) {
            const value = max - range * tick / 4;
            const labelX = seriesIndex === 1 && series.length > 1 ? width - padding.right + 7 : padding.left - 7;
            ctx.fillText(value.toFixed(1), labelX, padding.top + plotHeight * tick / 4);
        }

        ctx.textAlign = "center";
        ctx.textBaseline = "bottom";
        item.values.forEach((value, index) => {
            if (!Number.isFinite(value)) return;
            ctx.beginPath();
            ctx.fillStyle = tones[seriesIndex % tones.length];
            ctx.arc(x(index), y(value), 2.5, 0, Math.PI * 2);
            ctx.fill();
            if (maxLength <= 8 || index === maxLength - 1) {
                ctx.font = "9px sans-serif";
                ctx.fillText(value.toFixed(1), x(index), y(value) - 4);
            }
        });

        ctx.textAlign = seriesIndex === 1 && series.length > 1 ? "right" : "left";
        ctx.textBaseline = "top";
        ctx.font = "10px sans-serif";
        ctx.fillText(item.label, seriesIndex === 1 && series.length > 1 ? width - 8 : padding.left, 8);
    });

    const dates = series[0].dates || [];
    const first = dates[0] ? new Date(dates[0]) : null;
    const last = dates[dates.length - 1] ? new Date(dates[dates.length - 1]) : null;
    ctx.fillStyle = "#68736d";
    ctx.font = "10px sans-serif";
    ctx.textBaseline = "top";
    ctx.textAlign = "left";
    if (first && !Number.isNaN(first.getTime())) {
        ctx.fillText(first.toLocaleString("pt-BR", { day: "2-digit", month: "2-digit", hour: "2-digit", minute: "2-digit" }), padding.left, height - padding.bottom + 12);
    }
    if (last && !Number.isNaN(last.getTime())) {
        ctx.textAlign = "right";
        ctx.fillText(last.toLocaleString("pt-BR", { day: "2-digit", month: "2-digit", hour: "2-digit", minute: "2-digit" }), width - padding.right, height - padding.bottom + 12);
    }
}

function showChartError(message) {
    ["environment-chart", "luminosity-chart"].forEach(id => {
        const canvas = document.getElementById(id);
        if (!canvas) return;

        const ratio = window.devicePixelRatio || 1;
        const width = Math.max(canvas.clientWidth, 320);
        const height = Math.max(canvas.clientHeight, 260);
        canvas.width = width * ratio;
        canvas.height = height * ratio;

        const ctx = canvas.getContext("2d");
        ctx.setTransform(ratio, 0, 0, ratio, 0, 0);
        ctx.clearRect(0, 0, width, height);
        ctx.fillStyle = "#b74b4b";
        ctx.font = "14px sans-serif";
        ctx.textAlign = "left";
        ctx.fillText(message, 18, 30);
    });
}

function renderCharts(rows) {
    drawSeries("environment-chart", [
        {
            label: "Temperatura °C",
            values: rows.map(item => item.dht_valid ? Number(item.temperature) : NaN),
            dates: rows.map(item => item.created_at)
        },
        {
            label: "Umidade %",
            values: rows.map(item => item.dht_valid ? Number(item.humidity) : NaN),
            dates: rows.map(item => item.created_at)
        }
    ]);

    drawSeries("luminosity-chart", [{
        label: "Luminosidade ADC",
        values: rows.map(item => Number(item.luminosity)),
        dates: rows.map(item => item.created_at)
    }]);

}

function renderTable(rows) {
    const message = document.getElementById("history-message");
    const wrapper = document.getElementById("history-table-wrapper");
    const body = document.getElementById("history-table-body");
    body.innerHTML = "";

    if (!rows.length) {
        wrapper.hidden = true;
        message.hidden = false;
        message.textContent = "Ainda não há histórico armazenado no ESP32.";
        document.getElementById("history-summary").textContent = "0 medições";
        return;
    }

    message.hidden = true;
    wrapper.hidden = false;
    document.getElementById("history-summary").textContent =
        rows.length + " ponto(s) das últimas 24 horas";

    rows.slice().reverse().forEach(item => {
        const tr = document.createElement("tr");
        const values = [
            fmt(item.created_at),
            devices[0]?.name || "EcoSense ESP32",
            item.dht_valid ? num(item.temperature) + " °C" : "N/A",
            item.dht_valid ? num(item.humidity) + " %" : "N/A",
            num(item.luminosity, 0) + " ADC"
        ];

        values.forEach(value => {
            const td = document.createElement("td");
            td.textContent = value;
            tr.appendChild(td);
        });
        body.appendChild(tr);
    });
}

function render() {
    renderCharts(measurements);
    renderTable(measurements);
}

async function load() {
    const message = document.getElementById("history-message");
    message.hidden = false;
    message.textContent = "Carregando histórico local de 24 horas...";

    try {
        [measurements, devices] = await Promise.all([
            getMeasurements(),
            getDevices()
        ]);
        render();
    } catch (error) {
        measurements = [];
        devices = [];
        message.classList.add("error-message");
        message.textContent = "Falha ao carregar histórico: " + error.message;
        document.getElementById("history-table-wrapper").hidden = true;
        showChartError("Falha ao carregar. Confira a conexão com o ESP32.");
    }
}

document.addEventListener("DOMContentLoaded", () => {
    document.getElementById("history-device")?.closest(".field")?.remove();
    document.getElementById("history-refresh")?.addEventListener("click", load);
    load();
});
