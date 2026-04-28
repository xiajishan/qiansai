/**
 * Data Model Configuration Manager
 * Manages the dynamic configuration of sensors and controls.
 */

const DEFAULT_DATA_MODEL = {
    sensors: [
        { id: 'temp', name: '温度', icon: 'fa-thermometer-half', color: 'orange', unit: '℃', cloudKey: 'Temp', min: 15, max: 32, dataType: 'float', step: 0.1 },
        { id: 'hum', name: '湿度', icon: 'fa-droplet', color: 'blue', unit: '%', cloudKey: 'Humi', min: 20, max: 80, dataType: 'float', step: 0.1 },
        { id: 'smoke', name: '烟雾浓度', icon: 'fa-wind', color: 'slate', unit: 'ppm', cloudKey: 'MQ2', min: 0, max: 100, dataType: 'int32', step: 1 },
        { id: 'water', name: '水位', icon: 'fa-water', color: 'cyan', unit: '%', cloudKey: 'Deep', min: 10, max: 90, dataType: 'float', step: 1 }
    ],
    controls: [
        { id: 'valve', name: '电磁阀', icon: 'fa-toggle-off', color: 'blue', cloudKey: 'Valve', dataType: 'bool', step: 1 },
        { id: 'fan', name: '排风扇', icon: 'fa-fan', color: 'cyan', cloudKey: 'Fun', dataType: 'bool', step: 1 },
        { id: 'led2', name: '报警灯', icon: 'fa-lightbulb', color: 'red', cloudKey: 'LED2', dataType: 'bool', step: 1 },
        { id: 'led1', name: '照明灯', icon: 'fa-lightbulb', color: 'yellow', cloudKey: 'LED1', dataType: 'bool', step: 1 },
        { id: 'buzzer', name: '蜂鸣器', icon: 'fa-bullhorn', color: 'orange', cloudKey: 'Buzzer', dataType: 'bool', step: 1 }
    ]
};

// Common FontAwesome icons for the user to select
const COMMON_ICONS = [
    'fa-thermometer-half', 'fa-droplet', 'fa-wind', 'fa-water', 'fa-fire', 
    'fa-bolt', 'fa-lightbulb', 'fa-fan', 'fa-toggle-on', 'fa-toggle-off', 
    'fa-bell', 'fa-bullhorn', 'fa-plug', 'fa-power-off', 'fa-microchip', 
    'fa-server', 'fa-battery-full', 'fa-smog', 'fa-cloud', 'fa-sun',
    'fa-snowflake', 'fa-lock', 'fa-unlock', 'fa-video', 'fa-camera',
    'fa-door-open', 'fa-door-closed', 'fa-car-battery', 'fa-satellite-dish'
];

function getDataModel() {
    try {
        const saved = localStorage.getItem('iot_data_model');
        if (saved) {
            return JSON.parse(saved);
        }
    } catch (e) {
        console.error('Error loading data model:', e);
    }
    return DEFAULT_DATA_MODEL;
}

function saveDataModel(model) {
    localStorage.setItem('iot_data_model', JSON.stringify(model));
}

// Helper to determine decimal places based on data type and step
function getDecimals(dataType, step) {
    if (dataType === 'int32') return 0;
    if (step === undefined || step === null) return 1;
    const stepStr = String(step);
    if (stepStr.includes('.')) {
        return stepStr.split('.')[1].length;
    }
    return 0;
}

// UI Color mapping helpers — dark sci-fi theme
const COLOR_HEX = {
    orange: '#f97316', blue: '#3b82f6', slate: '#64748b', cyan: '#06b6d4',
    teal: '#14b8a6', yellow: '#eab308', red: '#ef4444', green: '#22c55e',
    purple: '#a855f7', pink: '#ec4899'
};

function getColorStyle(color) {
    const hex = COLOR_HEX[color] || COLOR_HEX['slate'];
    const r = parseInt(hex.slice(1,3),16), g = parseInt(hex.slice(3,5),16), b = parseInt(hex.slice(5,7),16);
    return {
        iconBg: `rgba(${r},${g},${b},0.15)`,
        iconBorder: `rgba(${r},${g},${b},0.25)`,
        iconColor: hex,
        badgeBg: `rgba(${r},${g},${b},0.1)`,
        badgeColor: hex
    };
}

// Login guard — call on every protected page
function requireLogin() {
    if (!localStorage.getItem('iot_logged_in')) {
        window.location.replace('login.html');
    }
}

function logout() {
    localStorage.removeItem('iot_logged_in');
    window.location.href = 'login.html';
}
