import {Joystick} from './joystick.mjs';

const settingsKey = 'web-control-settings';

const settings = {
    maxSpeed: 1, // [m/s]
    maxRotationSpeed: 2, // [rad/s]
    throwSpeed: 7000,
    isSwapped: false
};

const ui = {
    status: document.querySelector('#status'),
    stopButton: document.querySelector('#stop'),
    startAiButton: document.querySelector('#start-ai'),
    throwerButtons: document.querySelectorAll('[data-thrower-state]'),
    ballSensors: document.querySelectorAll('.ball-sensor'),
    numberSettings: document.querySelectorAll('.number-setting'),
    swapCheckbox: document.querySelector('#is-swapped'),
    aiConfigurationButtons: document.querySelectorAll('[data-ai-key]')
};

const leftJoystick = new Joystick(document.querySelector('#left-joystick'));
const rightJoystick = new Joystick(document.querySelector('#right-joystick'));

let throwerState = 'IDLE';

/**
 * Works like click, but also for a second finger when the first one is on a joystick.
 * Browsers don't create click events for that. Nothing happens when the touch turns into scrolling.
 */
function onTap(button, callback) {
    button.addEventListener('pointerdown', (event) => button.setPointerCapture(event.pointerId));

    button.addEventListener('pointerup', (event) => {
        const isStartedOnButton = button.hasPointerCapture(event.pointerId);
        const isEndedOnButton = document.elementFromPoint(event.clientX, event.clientY) === button;

        if (isStartedOnButton && isEndedOnButton && event.button === 0 && !button.disabled) {
            callback();
        }
    });

    button.addEventListener('click', (event) => {
        const isFromKeyboard = event.detail === 0;

        if (isFromKeyboard) {
            callback();
        }
    });
}

function loadSettings() {
    const savedSettings = JSON.parse(localStorage.getItem(settingsKey)) || {};

    for (const key of Object.keys(settings)) {
        if (typeof savedSettings[key] === typeof settings[key]) {
            settings[key] = savedSettings[key];
        }
    }
}

function saveSettings() {
    localStorage.setItem(settingsKey, JSON.stringify(settings));
}

function initSettings() {
    loadSettings();

    for (const element of ui.numberSettings) {
        const input = element.querySelector('input');
        const [decreaseButton, increaseButton] = element.querySelectorAll('button');

        const update = () => {
            if (!isNaN(input.valueAsNumber)) {
                settings[input.name] = Math.min(Math.max(input.valueAsNumber, input.min), input.max);
                saveSettings();
            }

            input.value = settings[input.name];
        };

        input.value = settings[input.name];
        input.addEventListener('change', update);

        onTap(decreaseButton, () => {
            input.stepDown();
            update();
        });

        onTap(increaseButton, () => {
            input.stepUp();
            update();
        });
    }

    ui.swapCheckbox.checked = settings.isSwapped;

    ui.swapCheckbox.addEventListener('change', () => {
        settings.isSwapped = ui.swapCheckbox.checked;

        saveSettings();
        updateJoystickModes();
    });

    updateJoystickModes();
}

function updateJoystickModes() {
    getDriveJoystick().setMode('Drive', false);
    getRotationJoystick().setMode('Turn', true);
}

function getDriveJoystick() {
    return settings.isSwapped ? rightJoystick : leftJoystick;
}

function getRotationJoystick() {
    return settings.isSwapped ? leftJoystick : rightJoystick;
}

/**
 * @returns {{x: number, y: number, w: number}} Speeds in [m/s] and [rad/s], same directions as in web-control.js
 */
export function getDriveInput() {
    return {
        x: getDriveJoystick().x * settings.maxSpeed,
        y: getDriveJoystick().y * settings.maxSpeed,
        w: -getRotationJoystick().x * settings.maxRotationSpeed
    };
}

export function releaseJoysticks() {
    leftJoystick.release();
    rightJoystick.release();
}

function getStatus(state, isAiInControl) {
    if (!state) {
        return {text: 'Not connected', type: 'error'};
    }

    if (isAiInControl) {
        const isWaiting = state.ai.motionState === 'IDLE';

        return {
            text: `AI is ${isWaiting ? 'waiting for start signal' : 'driving'}. Press Stop to take over.`,
            type: 'warning'
        };
    }

    if (state.isOtherClientInControl) {
        return {text: 'Another device is in control. Press Stop to take over.', type: 'warning'};
    }

    if (!state.hasMainboardFeedback) {
        return {text: 'No data from mainboard', type: 'warning'};
    }

    return {text: 'Ready to drive', type: 'ok'};
}

/**
 * @param {?Object} state Last state from the server, null if it is not connected
 */
export function renderState(state) {
    const isAiInControl = Boolean(state && state.ai && !state.ai.isManualOverride);
    const canControl = Boolean(state && !state.isOtherClientInControl);
    const canDrive = canControl && !isAiInControl;
    const status = getStatus(state, isAiInControl);

    if (ui.status.innerText !== status.text) {
        ui.status.innerText = status.text;
    }

    ui.status.className = status.type;

    leftJoystick.setEnabled(canDrive);
    rightJoystick.setEnabled(canDrive);

    ui.stopButton.disabled = !state;
    ui.startAiButton.disabled = !(canDrive && state.ai);

    throwerState = state ? state.throwerState : 'IDLE';

    for (const button of ui.throwerButtons) {
        const isActive = button.dataset.throwerState === throwerState;

        button.disabled = !(canDrive && (isActive || state.allowedThrowerStates.includes(button.dataset.throwerState)));
        button.setAttribute('aria-pressed', isActive);
    }

    for (const [index, element] of ui.ballSensors.entries()) {
        element.classList.toggle('active', Boolean(state && state.balls[index]));
    }

    for (const button of ui.aiConfigurationButtons) {
        const {aiKey, aiValue} = button.dataset;

        button.disabled = !(canControl && state.ai);
        button.setAttribute('aria-pressed', Boolean(state && state.ai && state.ai[aiKey] === JSON.parse(aiValue)));
    }
}

/**
 * @param {function(Object)} send Function for sending messages to the server
 */
export function runGui(send) {
    const stop = () => {
        // Fingers that are still on the joysticks must not start the robot again
        releaseJoysticks();
        send({type: 'stop'});
    };

    initSettings();

    // Stops already when the button is touched, click is for keyboard
    ui.stopButton.addEventListener('pointerdown', stop);
    ui.stopButton.addEventListener('click', stop);

    for (const button of ui.throwerButtons) {
        onTap(button, () => {
            const state = button.dataset.throwerState;

            send({type: 'thrower', state: state === throwerState ? 'IDLE' : state, speed: settings.throwSpeed});
        });
    }

    ui.startAiButton.addEventListener('click', () => send({type: 'start_ai'}));

    for (const button of ui.aiConfigurationButtons) {
        const {aiKey, aiValue} = button.dataset;

        button.addEventListener('click', () => {
            send({type: 'ai_configuration', key: aiKey, value: JSON.parse(aiValue)});
        });
    }

    renderState(null);
}
