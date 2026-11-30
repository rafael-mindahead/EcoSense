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

export async function getMeasurements(limit = 100) {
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