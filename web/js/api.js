const API_BASE_URL = window.ECOSENSE_API_BASE_URL || "";

async function request(endpoint, options = {}) {
    const response = await fetch(`${API_BASE_URL}${endpoint}`, options);
    const contentType = response.headers.get("content-type") || "";

    const data = contentType.includes("application/json")
        ? await response.json()
        : await response.text();

    if (!response.ok) {
        const message = typeof data === "object"
            ? data.error || data.message || "Erro ao acessar o ESP32"
            : data || "Erro ao acessar o ESP32";

        throw new Error(message);
    }

    return data;
}

function postForm(endpoint, values) {
    return request(endpoint, {
        method: "POST",
        headers: {
            "Content-Type": "application/x-www-form-urlencoded"
        },
        body: new URLSearchParams(values)
    });
}

function normalizeMeasurement(sample) {
    const epoch = Number(sample.epoch);

    return {
        ...sample,
        device_id: sample.device_id || 1,
        created_at: epoch > 0
            ? new Date(epoch * 1000).toISOString()
            : null
    };
}

export function getStatus() {
    return request("/api/status");
}

export async function getApiHealth() {
    const status = await getStatus();

    return {
        service: "Servidor embarcado ESP32",
        status: status.wifi_connected || status.ap_active
            ? "online"
            : "starting"
    };
}

export async function getLatestMeasurement() {
    const sample = await request("/api/sensors/latest");
    return normalizeMeasurement(sample);
}

export async function getMeasurements(limit = Infinity) {
    const samples = await request("/api/sensors/history");

    if (!Array.isArray(samples)) {
        return [];
    }

    return samples
        .map(normalizeMeasurement)
        .slice(-limit);
}

export async function getDevices() {
    const status = await getStatus();

    return [{
        id: status.device_id || 1,
        name: "EcoSense ESP32",
        device_code: `ESP32-${status.device_id || 1}`,
        status: status.wifi_connected || status.ap_active
            ? "online"
            : "offline",
        last_seen: new Date().toISOString(),
        station_ip: status.station_ip,
        ap_ip: status.ap_ip,
        rssi_dbm: status.rssi_dbm,
        mqtt_connected: status.mqtt_connected,
        version: status.version
    }];
}

export async function getAlerts() {
    const logText = await request("/api/logs");

    return String(logText)
        .split("\n")
        .filter(Boolean)
        .map((line, index) => {
            const [created_at, level, ...message] = line.split("|");

            return {
                id: index + 1,
                status: "open",
                level,
                metric: level === "ERROR" ? "Erro" : "Aviso",
                message: message.join("|"),
                created_at
            };
        })
        .filter(item =>
            item.level === "WARNING" || item.level === "ERROR"
        );
}

export async function resolveAlert() {
    throw new Error(
        "Os logs persistentes do ESP32 não são removidos pela interface."
    );
}

export function controlFan(_deviceId, command) {
    return postForm("/api/actuator", {
        actuator: "fan",
        command
    });
}

export function controlExhaust(_deviceId, command) {
    return postForm("/api/actuator", {
        actuator: "exhaust",
        command
    });
}

export function getPerformance() {
    return request("/api/performance");
}

export function getConfig() {
    return request("/api/config");
}

export function saveSensorInterval(intervalMs) {
    return postForm("/api/config/sample", {
        interval_ms: String(intervalMs)
    });
}

export function saveWifi(ssid, password) {
    return postForm("/api/config/wifi", {
        ssid,
        password
    });
}

export function saveMqttHost(host) {
    return postForm("/api/config/mqtt", { host });
}

export function requestLightSleep(seconds) {
    return postForm("/api/energy/light-sleep", {
        seconds: String(seconds)
    });
}

export function getLogsText() {
    return request("/api/logs");
}

// Mantidas para não quebrar páginas antigas da interface.
export async function getSensorLimits() {
    throw new Error(
        "Limites de sensores não estão disponíveis na API local do ESP32."
    );
}

export async function saveSensorLimit() {
    throw new Error(
        "Limites de sensores não estão disponíveis na API local do ESP32."
    );
}

// ---------- Atuadores (modo manual/automatico) ----------

export function getActuators() {
    return request("/api/actuators");
}

export function setActuatorMode(mode) {
    return postForm("/api/actuators/mode", { mode });
}

export function saveActuatorLimits(values) {
    return postForm("/api/config/actuators", values);
}

// ---------- Logs persistentes / armazenamento ----------

function adminHeaders(password) {
    return { Authorization: "Basic " + btoa("admin:" + password) };
}

export function getLogStats() {
    return request("/api/logs/stats");
}

export function getStorage() {
    return request("/api/storage");
}

export function clearLogs(password) {
    return request("/api/logs/clear", {
        method: "POST",
        headers: adminHeaders(password)
    });
}

// ---------- Sistema ----------

export function restartDevice(password) {
    return request("/api/system/restart", {
        method: "POST",
        headers: adminHeaders(password)
    });
}

export function factoryReset(password) {
    return request("/api/config/reset", {
        method: "POST",
        headers: adminHeaders(password)
    });
}

// Envia o horario do navegador quando o ESP nao tem NTP (ex.: modo AP).
export async function syncClockIfNeeded() {
    try {
        const status = await getStatus();
        if (status.time_synchronized) return false;
        await postForm("/api/time", {
            epoch: String(Math.floor(Date.now() / 1000))
        });
        return true;
    } catch {
        return false;
    }
}

// ---------- OTA ----------

export function getOtaStatus() {
    return request("/api/ota/status");
}

// Envia o firmware em blocos. Se a conexao cair, consulta quantos bytes o
// ESP ja gravou e continua dali, em vez de recomecar.
const OTA_CHUNK_BYTES = 64 * 1024;
const OTA_MAX_RETRIES = 10;

const pause = ms => new Promise(resolve => setTimeout(resolve, ms));

async function fetchWithTimeout(url, options, ms) {
    const controller = new AbortController();
    const timer = setTimeout(() => controller.abort(), ms);
    try {
        const response = await fetch(url, { ...options, signal: controller.signal });
        const text = await response.text();
        let data = {};
        try { data = JSON.parse(text); } catch { /* resposta sem JSON */ }
        return { status: response.status, data };
    } finally {
        clearTimeout(timer);
    }
}

export async function uploadFirmware(file, password, onProgress) {
    if (!file || !file.size) throw new Error("Selecione o arquivo firmware.bin.");

    const session = Date.now().toString(36) + Math.random().toString(36).slice(2);
    let offset = 0;
    let failures = 0;

    while (true) {
        const form = new FormData();
        form.append("firmware", file.slice(offset, offset + OTA_CHUNK_BYTES), "firmware.bin");

        const query = new URLSearchParams({ session, offset, size: file.size });
        let result = null;

        try {
            result = await fetchWithTimeout(
                API_BASE_URL + "/api/ota/chunk?" + query,
                { method: "POST", headers: adminHeaders(password), body: form },
                60000
            );
        } catch { /* conexao perdida: consulta o estado abaixo */ }

        if (result && result.status !== 200 && result.status !== 409) {
            throw new Error(result.data.error || "Falha no OTA (HTTP " + result.status + ")");
        }

        let state = result?.status === 200 ? result.data : null;

        if (state) {
            failures = 0;
        } else {
            // Sem resposta, ou posicao divergente: pergunta ao ESP.
            const reason = result?.data?.error || "Conexão perdida durante o upload";
            if (++failures > OTA_MAX_RETRIES) throw new Error(reason);
            await pause(1500);

            try {
                const answer = await fetchWithTimeout(API_BASE_URL + "/api/ota/status", {}, 15000);
                if (answer.status === 200) state = answer.data;
            } catch { /* tenta de novo */ }

            if (!state) continue;

            if (state.session !== session) {
                if (result || offset > 0) throw new Error(reason);
                continue;
            }

            if (state.state === "error") throw new Error(state.error || reason);
        }

        offset = Number(state.received_bytes) || 0;
        onProgress?.(Math.floor((offset / file.size) * 100));

        if (state.state === "success") return state;
    }
}
