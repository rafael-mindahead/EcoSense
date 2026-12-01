import "./navigation.js";

import {
    getMeasurements,
    getDevices
} from "./api.js";

let measurements = [];
let devices = [];

const fmt = value => {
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
};

const num = (value, decimals = 1) => {
    const number = Number(value);

    return Number.isFinite(number)
        ? number.toFixed(decimals)
        : "--";
};

function isDhtValid(item) {
    return (
        item.dht_valid !== false &&
        item.temperature != null &&
        item.humidity != null &&
        Number.isFinite(Number(item.temperature)) &&
        Number.isFinite(Number(item.humidity))
    );
}

function drawSeries(canvasId, series) {
    const canvas = document.getElementById(canvasId);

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

    const hasValues = series.some(item =>
        item.values.some(Number.isFinite)
    );

    if (!hasValues) {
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

    const padding = {
        left: 58,
        right: series.length > 1 ? 58 : 18,
        top: 28,
        bottom: 42
    };

    const plotWidth =
        width - padding.left - padding.right;

    const plotHeight =
        height - padding.top - padding.bottom;

    const maxLength = Math.max(
        ...series.map(item => item.values.length)
    );

    const tones = [
        "#2f6f4f",
        "#397da1",
        "#bd8b17"
    ];

    ctx.strokeStyle = "#e4e9e5";
    ctx.fillStyle = "#68736d";
    ctx.font = "10px sans-serif";

    for (let tick = 0; tick <= 4; tick++) {
        const positionY =
            padding.top + (plotHeight * tick) / 4;

        ctx.beginPath();
        ctx.moveTo(padding.left, positionY);
        ctx.lineTo(width - padding.right, positionY);
        ctx.stroke();
    }

    series.forEach((item, seriesIndex) => {
        const validValues =
            item.values.filter(Number.isFinite);

        if (!validValues.length) {
            return;
        }

        const minValue = Math.min(...validValues);
        const maxValue = Math.max(...validValues);
        const spread = maxValue - minValue;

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
            (plotWidth / Math.max(maxLength - 1, 1));

        const color =
            tones[seriesIndex % tones.length];

        ctx.strokeStyle = color;
        ctx.lineWidth = 2;
        ctx.beginPath();

        item.values.forEach((value, index) => {
            if (!Number.isFinite(value)) {
                return;
            }

            const previousValue =
                item.values[index - 1];

            if (
                index === 0 ||
                !Number.isFinite(previousValue)
            ) {
                ctx.moveTo(x(index), y(value));
            } else {
                ctx.lineTo(x(index), y(value));
            }
        });

        ctx.stroke();

        ctx.fillStyle = color;
        ctx.font = "10px sans-serif";
        ctx.textBaseline = "middle";

        const rightAxis =
            seriesIndex === 1 &&
            series.length > 1;

        ctx.textAlign = rightAxis
            ? "left"
            : "right";

        for (let tick = 0; tick <= 4; tick++) {
            const value =
                max - (range * tick) / 4;

            const positionY =
                padding.top +
                (plotHeight * tick) / 4;

            const labelX = rightAxis
                ? width - padding.right + 7
                : padding.left - 7;

            const decimals =
                item.decimals ?? 1;

            ctx.fillText(
                value.toFixed(decimals),
                labelX,
                positionY
            );
        }

        ctx.textAlign = "center";
        ctx.textBaseline = "bottom";

        item.values.forEach((value, index) => {
            if (!Number.isFinite(value)) {
                return;
            }

            ctx.beginPath();
            ctx.fillStyle = color;

            ctx.arc(
                x(index),
                y(value),
                2.5,
                0,
                Math.PI * 2
            );

            ctx.fill();

            if (
                maxLength <= 8 ||
                index === maxLength - 1
            ) {
                const decimals =
                    item.decimals ?? 1;

                ctx.font = "9px sans-serif";

                ctx.fillText(
                    value.toFixed(decimals),
                    x(index),
                    y(value) - 4
                );
            }
        });

        ctx.textAlign = rightAxis
            ? "right"
            : "left";

        ctx.textBaseline = "top";
        ctx.font = "10px sans-serif";

        ctx.fillText(
            item.label,
            rightAxis
                ? width - 8
                : padding.left,
            8
        );
    });

    const dates = series[0]?.dates || [];

    const first = dates[0]
        ? new Date(dates[0])
        : null;

    const last = dates[dates.length - 1]
        ? new Date(dates[dates.length - 1])
        : null;

    ctx.fillStyle = "#68736d";
    ctx.font = "10px sans-serif";
    ctx.textBaseline = "top";
    ctx.textAlign = "left";

    if (first && !Number.isNaN(first.getTime())) {
        ctx.fillText(
            first.toLocaleString("pt-BR", {
                day: "2-digit",
                month: "2-digit",
                hour: "2-digit",
                minute: "2-digit"
            }),
            padding.left,
            height - padding.bottom + 12
        );
    }

    if (last && !Number.isNaN(last.getTime())) {
        ctx.textAlign = "right";

        ctx.fillText(
            last.toLocaleString("pt-BR", {
                day: "2-digit",
                month: "2-digit",
                hour: "2-digit",
                minute: "2-digit"
            }),
            width - padding.right,
            height - padding.bottom + 12
        );
    }
}

function showChartError(message) {
    [
        "environment-chart",
        "luminosity-chart"
    ].forEach(id => {
        const canvas = document.getElementById(id);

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

        ctx.fillStyle = "#b74b4b";
        ctx.font = "14px sans-serif";
        ctx.textAlign = "left";

        ctx.fillText(message, 18, 30);
    });
}

function renderCharts(rows) {
    const dates =
        rows.map(item => item.created_at);

    drawSeries("environment-chart", [
        {
            label: "Temperatura °C",
            values: rows.map(item =>
                isDhtValid(item)
                    ? Number(item.temperature)
                    : NaN
            ),
            dates,
            decimals: 1
        },
        {
            label: "Umidade %",
            values: rows.map(item =>
                isDhtValid(item)
                    ? Number(item.humidity)
                    : NaN
            ),
            dates,
            decimals: 1
        }
    ]);

    drawSeries("luminosity-chart", [
        {
            label: "Luminosidade ADC",
            values: rows.map(item => {
                const value =
                    Number(item.luminosity);

                return Number.isFinite(value)
                    ? value
                    : NaN;
            }),
            dates,
            decimals: 0
        }
    ]);
}

function renderTable(rows) {
    const message =
        document.getElementById("history-message");

    const wrapper =
        document.getElementById(
            "history-table-wrapper"
        );

    const body =
        document.getElementById(
            "history-table-body"
        );

    if (!message || !wrapper || !body) {
        return;
    }

    body.innerHTML = "";

    if (!rows.length) {
        wrapper.hidden = true;
        message.hidden = false;

        message.textContent =
            "Ainda não há histórico armazenado no ESP32.";

        const summary =
            document.getElementById(
                "history-summary"
            );

        if (summary) {
            summary.textContent = "0 medições";
        }

        return;
    }

    message.hidden = true;
    wrapper.hidden = false;

    const summary =
        document.getElementById(
            "history-summary"
        );

    if (summary) {
        summary.textContent =
            `${rows.length} ponto(s) das últimas 24 horas`;
    }

    rows
        .slice()
        .reverse()
        .forEach(item => {
            const tr =
                document.createElement("tr");

            const dhtValid =
                isDhtValid(item);

            const values = [
                fmt(item.created_at),
                devices[0]?.name ||
                    "EcoSense ESP32",
                dhtValid
                    ? `${num(item.temperature)} °C`
                    : "N/A",
                dhtValid
                    ? `${num(item.humidity)} %`
                    : "N/A",
                `${num(item.luminosity, 0)} ADC`,
                item.fan_on === undefined
                    ? "--"
                    : `Vent. ${item.fan_on ? "ON" : "OFF"} / ` +
                      `Exaust. ${item.exhaust_on ? "ON" : "OFF"}`
            ];

            values.forEach(value => {
                const td =
                    document.createElement("td");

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
    const message =
        document.getElementById(
            "history-message"
        );

    if (!message) {
        return;
    }

    message.hidden = false;
    message.classList.remove("error-message");

    message.textContent =
        "Carregando histórico local de 24 horas...";

    try {
        const responses = await Promise.all([
            getMeasurements(),
            getDevices()
        ]);

        measurements = Array.isArray(responses[0])
            ? responses[0]
            : [];

        devices = Array.isArray(responses[1])
            ? responses[1]
            : [];

        measurements.sort((a, b) => {
            return (
                new Date(a.created_at) -
                new Date(b.created_at)
            );
        });

        render();
    } catch (error) {
        measurements = [];
        devices = [];

        message.classList.add("error-message");

        message.textContent =
            "Falha ao carregar histórico: " +
            error.message;

        const wrapper =
            document.getElementById(
                "history-table-wrapper"
            );

        if (wrapper) {
            wrapper.hidden = true;
        }

        const summary =
            document.getElementById(
                "history-summary"
            );

        if (summary) {
            summary.textContent =
                "Histórico indisponível";
        }

        showChartError(
            "Falha ao carregar. Confira a conexão com o ESP32."
        );
    }
}

document.addEventListener(
    "DOMContentLoaded",
    () => {
        document
            .getElementById("history-device")
            ?.closest(".field")
            ?.remove();

        document
            .getElementById("history-refresh")
            ?.addEventListener("click", load);

        load();
    }
);
