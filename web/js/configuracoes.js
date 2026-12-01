import "./navigation.js";
import {
    getConfig,
    saveSensorInterval,
    saveWifi,
    saveMqttHost,
    requestLightSleep,
    getStatus,
    getOtaStatus,
    uploadFirmware,
    restartDevice,
    factoryReset
} from "./api.js";

const message = document.getElementById("message");

function feedback(text, error = false) {
    message.textContent = text;
    message.classList.toggle("error-message", error);
}

async function load() {
    try {
        const config = await getConfig();
        document.getElementById("sample-ms").value = config.sensor_interval_ms;
        document.getElementById("sample-ms").min = config.min_sensor_interval_ms;
        document.getElementById("sample-ms").max = config.max_sensor_interval_ms;
        document.getElementById("ssid").value = config.wifi_ssid || "";
        document.getElementById("mqtt-host").value = config.mqtt_host || "";
    } catch (error) {
        feedback("Não foi possível carregar a configuração: " + error.message, true);
    }
}

document.getElementById("sample-form")?.addEventListener("submit", async event => {
    event.preventDefault();
    try {
        await saveSensorInterval(Number(document.getElementById("sample-ms").value));
        feedback("Intervalo de leitura salvo.");
    } catch (error) {
        feedback(error.message, true);
    }
});

document.getElementById("wifi-form")?.addEventListener("submit", async event => {
    event.preventDefault();
    try {
        await saveWifi(
            document.getElementById("ssid").value.trim(),
            document.getElementById("wifi-password").value
        );
        feedback("Wi-Fi salvo. O ESP32 tentará a nova rede; o navegador pode perder a conexão.");
    } catch (error) {
        feedback(error.message, true);
    }
});

document.getElementById("mqtt-form")?.addEventListener("submit", async event => {
    event.preventDefault();
    try {
        await saveMqttHost(document.getElementById("mqtt-host").value.trim());
        feedback("Broker MQTT opcional atualizado.");
    } catch (error) {
        feedback(error.message, true);
    }
});

document.getElementById("sleep-form")?.addEventListener("submit", async event => {
    event.preventDefault();
    try {
        await requestLightSleep(Number(document.getElementById("sleep-seconds").value));
        feedback("Light Sleep agendado. A conexão será retomada após o despertar.");
    } catch (error) {
        feedback(error.message, true);
    }
});

function setText(id, value) {
    const element = document.getElementById(id);
    if (element) element.textContent = value;
}

function kb(bytes) {
    return (Number(bytes || 0) / 1024).toFixed(0) + " KB";
}

async function loadSystem() {
    try {
        const [ota, status] = await Promise.all([getOtaStatus(), getStatus()]);
        setText("ota-version", ota.version);
        setText("ota-build", ota.build);
        setText("ota-running", ota.running_partition);
        setText("ota-next", ota.next_partition);
        setText("ota-free", kb(ota.free_sketch_space));
        setText("ota-state", ota.state === "idle"
            ? "nenhum desde o boot"
            : ota.state + (ota.error ? " (" + ota.error + ")" : "") +
              " via " + ota.source + ", " + kb(ota.received_bytes));

        setText("sys-boots", status.boot_count);
        setText("sys-reset", status.reset_reason);
        setText("sys-time", status.time_synchronized
            ? "sincronizado (" + status.time_source + ")"
            : "sem sincronização");
        setText("sys-fs", kb(status.fs_used_bytes) + " de " + kb(status.fs_total_bytes));
    } catch (error) {
        feedback("Não foi possível carregar o estado do sistema: " + error.message, true);
    }
}

// Aguarda o ESP voltar depois do reinicio e recarrega a pagina.
function waitForReboot(text, previousBoot) {
    feedback(text);
    let attempts = 0;
    const timer = setInterval(async () => {
        attempts++;
        try {
            const status = await getStatus();
            // Ainda e o boot antigo: o reinicio nao aconteceu.
            if (previousBoot !== undefined && status.boot_count === previousBoot) return;
            clearInterval(timer);
            location.reload();
        } catch {
            if (attempts > 60) {
                clearInterval(timer);
                feedback("O ESP32 não respondeu após o reinício. Verifique a rede/IP.", true);
            }
        }
    }, 2000);
}

document.getElementById("ota-form")?.addEventListener("submit", async event => {
    event.preventDefault();
    const file = document.getElementById("ota-file").files[0];
    const password = document.getElementById("ota-password").value;
    const progress = document.getElementById("ota-progress");
    const button = event.submitter;

    if (!file || !file.name.endsWith(".bin")) {
        feedback("Selecione o arquivo firmware.bin.", true);
        return;
    }

    if (button) button.disabled = true;
    progress.hidden = false;
    progress.value = 0;

    try {
        const previousBoot = (await getStatus()).boot_count;
        await uploadFirmware(file, password, percent => {
            progress.value = percent;
            feedback("Enviando firmware: " + percent + "%");
        });
        // So recarrega quando o contador de boots mudar.
        waitForReboot("Firmware validado. Reiniciando o ESP32...", previousBoot);
    } catch (error) {
        feedback(error.message, true);
        loadSystem();
    } finally {
        if (button) button.disabled = false;
    }
});

document.getElementById("restart-button")?.addEventListener("click", async () => {
    try {
        await restartDevice(document.getElementById("admin-password").value);
        setTimeout(() => waitForReboot("Reiniciando o ESP32..."), 3000);
    } catch (error) {
        feedback(error.message, true);
    }
});

document.getElementById("reset-button")?.addEventListener("click", async () => {
    if (!confirm("Apagar todas as configurações salvas (Wi-Fi, MQTT, intervalo, atuadores)?")) return;
    try {
        await factoryReset(document.getElementById("admin-password").value);
        feedback("Configurações apagadas. O ESP32 vai reiniciar com os valores padrão; se o Wi-Fi mudar, reconecte pelo AP EcoSense-Setup.");
    } catch (error) {
        feedback(error.message, true);
    }
});

document.addEventListener("DOMContentLoaded", () => {
    load();
    loadSystem();
});
