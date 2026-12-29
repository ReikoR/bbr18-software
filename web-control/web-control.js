const http = require('http');
const path = require('path');
const express = require('express');
const WebSocket = require('ws');
const HubCom = require('../common/HubCom');
const omniMotion = require('../ai/omni-motion');
const util = require('../ai/util');
const publicConf = require('./public-conf.json');

/**
 * Message from the web page. Types:
 * - drive: Drive with speeds x, y and w. Has to be repeated, robot is stopped when the messages stop coming.
 * - thrower: Change thrower state to the given state. Speed is used for throwing.
 * - stop: Stop the robot and take control from AI and from other clients.
 * - start_ai: Give control to AI.
 * - ai_configuration: Set basketColour or isCompetition of AI.
 *
 * @typedef {Object} ClientMessage
 * @property {string} type
 * @property {number} [x] Sideways speed, positive is right [m/s]
 * @property {number} [y] Forward speed [m/s]
 * @property {number} [w] Angular velocity, positive is counterclockwise [rad/s]
 * @property {string} [state]
 * @property {number} [speed]
 * @property {string} [key]
 * @property {string|boolean} [value]
 */

const maxSpeed = 3; // [m/s]
const maxRotationSpeed = 8; // [rad/s]
const maxThrowSpeed = 19000;

const commandSendDelay = 20;
const stateSendDelay = 100;
const subscribeDelay = 2000;

// Robot is stopped if the controlling client has been quiet for this long, connection is probably lost
const inputTimeoutDelay = 500;

// Mainboard sends feedback after every command, but only about once per second when there are no commands
const feedbackTimeoutDelay = 2500;

// AI sends its state after every feedback, so it is not running if feedback has been coming for this long without it
const aiStateTimeoutDelay = 1500;

// Stop command is repeated after losing the controlling client, because a single UDP message could get lost
const stopCommandCount = 50;

const throwerStates = {
    IDLE: 'IDLE',
    GRAB_BALL: 'GRAB_BALL',
    EJECT_BALL: 'EJECT_BALL',
    THROW_BALL: 'THROW_BALL'
};

// Thrower motor driver can't handle changing from throwing to grabbing or ejecting while the motor is running,
// that is why throwing has to be stopped first
const allowedThrowerStateChanges = {
    IDLE: [throwerStates.GRAB_BALL, throwerStates.EJECT_BALL, throwerStates.THROW_BALL],
    GRAB_BALL: [throwerStates.IDLE, throwerStates.THROW_BALL],
    EJECT_BALL: [throwerStates.IDLE],
    THROW_BALL: [throwerStates.IDLE]
};

const aiConfigurationValues = {
    basketColour: ['blue', 'magenta'],
    isCompetition: [true, false]
};

let controllingClient = null;
let inputTimeout = null;
let remainingStopCommandCount = 0;

// Whether the last command sent to mainboard was to stop, robot must not be left driving when no more commands are sent
let isStopSent = true;

let driveInput = {x: 0, y: 0, w: 0};
let throwerState = throwerStates.IDLE;
let throwSpeed = 7000;
let ejectStartTime = 0;

let balls = [false, false];
let lastFeedbackTime = 0;

// Last state sent by AI, null if AI is not running
let aiState = null;

// Time of the first feedback that AI has not answered with its state, null if there is none
let unansweredFeedbackTime = null;

const app = express();
const server = http.createServer(app);
const wss = new WebSocket.Server({server});

app.use(express.static(path.join(__dirname, 'web')));

wss.on('connection', (ws, req) => {
    const address = req.socket.remoteAddress;

    console.log('Client connected', address);

    ws.on('message', (message) => {
        try {
            handleClientMessage(JSON.parse(message.toString()), ws);
        } catch (error) {
            console.error(error);
        }
    });

    ws.on('close', () => {
        console.log('Client disconnected', address);

        if (ws === controllingClient) {
            releaseControl();
        }
    });

    ws.on('error', console.error);
});

server.listen(publicConf.webPort, () => {
    console.log('Listening on %d', server.address().port);
    console.log('http://localhost:' + server.address().port);
});

const hubCom = new HubCom(publicConf.port, publicConf.hubIpAddress, publicConf.hubPort, () => {
    clearInterval(commandSendInterval);

    if (!isStopSent) {
        resetCommands();
        sendSpeeds();
    }
});

hubCom.on('info', handleInfo);

// Robot would keep driving with the last sent speeds if the process just died
process.on('uncaughtException', (error) => {
    console.error(error);

    process.exitCode = 1;
    hubCom.close();
});

/**
 * @param {ClientMessage} info
 * @param {WebSocket} ws
 */
function handleClientMessage(info, ws) {
    if (info.type === 'drive') {
        handleDrive(info, ws);
        return;
    }

    if (info.type === 'stop') {
        takeControl(ws);
        setManualOverride(true);
        return;
    }

    if (controllingClient === null) {
        takeControl(ws);
    }

    if (ws !== controllingClient) {
        return;
    }

    switch (info.type) {
        case 'thrower':
            handleThrower(info);
            break;
        case 'start_ai':
            if (aiState !== null) {
                setManualOverride(false);
            }

            break;
        case 'ai_configuration':
            handleAiConfiguration(info);
            break;
    }
}

/**
 * @param {ClientMessage} info
 * @param {WebSocket} ws
 */
function handleDrive({x, y, w}, ws) {
    if (![x, y, w].every(Number.isFinite)) {
        return;
    }

    // All clients repeat their input all the time, but control is only given to a client that starts driving
    if (controllingClient === null && (x !== 0 || y !== 0 || w !== 0)) {
        takeControl(ws);
    }

    if (ws !== controllingClient) {
        return;
    }

    const speedScale = Math.min(maxSpeed / Math.hypot(x, y), 1);

    driveInput = {
        x: x * speedScale,
        y: y * speedScale,
        w: util.clamped(w, -maxRotationSpeed, maxRotationSpeed)
    };

    restartInputTimeout();
}

/**
 * @param {ClientMessage} info
 */
function handleThrower({state, speed}) {
    if (!getAllowedThrowerStates().includes(state)) {
        return;
    }

    if (state === throwerStates.EJECT_BALL) {
        ejectStartTime = Date.now();
    } else if (state === throwerStates.THROW_BALL && Number.isFinite(speed)) {
        throwSpeed = util.clamped(speed, 0, maxThrowSpeed);
    }

    setThrowerState(state);
}

/**
 * @param {ClientMessage} info
 */
function handleAiConfiguration({key, value}) {
    const allowedValues = aiConfigurationValues[key];

    if (Array.isArray(allowedValues) && allowedValues.includes(value)) {
        hubCom.send({type: 'message', topic: 'ai_configuration', key: key, value: value});
    }
}

function takeControl(ws) {
    controllingClient = ws;

    resetCommands();
    restartInputTimeout();
}

function releaseControl() {
    console.log('Controlling client lost');

    controllingClient = null;
    remainingStopCommandCount = stopCommandCount;

    clearTimeout(inputTimeout);
    resetCommands();
}

function restartInputTimeout() {
    clearTimeout(inputTimeout);
    inputTimeout = setTimeout(releaseControl, inputTimeoutDelay);
}

function resetCommands() {
    driveInput = {x: 0, y: 0, w: 0};
    setThrowerState(throwerStates.IDLE);
}

/**
 * AI sends its own commands to mainboard when manual override is not turned on
 * @returns {boolean}
 */
function isManualControl() {
    return aiState === null || aiState.isManualOverride === true;
}

/**
 * Has the same effect as toggling isManualOverride with ai_configuration, but is safe to repeat.
 * With toggling, pressing stop twice would give control back to AI.
 * @param {boolean} isManualOverride
 */
function setManualOverride(isManualOverride) {
    sendAiCommand('set_manual_control', isManualOverride);

    if (isManualOverride || !aiState.isCompetition) {
        sendAiCommand('set_motion_state', isManualOverride ? 'IDLE' : 'FIND_BALL');
        sendAiCommand('set_thrower_state', 'IDLE');
    }

    if (aiState !== null) {
        aiState.isManualOverride = isManualOverride;
    }
}

function sendAiCommand(command, state) {
    hubCom.send({type: 'message', topic: 'ai_command', commandInfo: {command: command, state: state}});
}

function handleInfo(info) {
    switch (info.topic) {
        case 'mainboard_feedback':
            handleMainboardFeedback(info.message);
            break;
        case 'ai_state':
            aiState = info.state;
            unansweredFeedbackTime = null;
            break;
    }
}

function hasMainboardFeedback() {
    return Date.now() - lastFeedbackTime < feedbackTimeoutDelay;
}

function handleMainboardFeedback(message) {
    const prevBalls = balls;

    balls = [message.ball1, message.ball2];
    lastFeedbackTime = Date.now();

    const isBallGrabbed = !prevBalls[1] && balls[1];
    const isBallThrown = prevBalls[1] && !balls[1];
    const isBallEjected = prevBalls[0] && !balls[0];

    if (
        (throwerState === throwerStates.GRAB_BALL && isBallGrabbed) ||
        (throwerState === throwerStates.THROW_BALL && isBallThrown) ||
        (throwerState === throwerStates.EJECT_BALL && isBallEjected)
    ) {
        setThrowerState(throwerStates.IDLE);
    }

    if (unansweredFeedbackTime === null) {
        unansweredFeedbackTime = lastFeedbackTime;
    } else if (lastFeedbackTime - unansweredFeedbackTime > aiStateTimeoutDelay) {
        aiState = null;
    }
}

function setThrowerState(newState) {
    if (throwerState !== newState) {
        console.log('Thrower state:', throwerState, '->', newState);

        throwerState = newState;
    }
}

function getAllowedThrowerStates() {
    return allowedThrowerStateChanges[throwerState].filter((state) => {
        // Grabbing ends when the ball arrives, which never happens if the ball is already there
        return !(state === throwerStates.GRAB_BALL && balls[1]);
    });
}

function getThrowerSpeed() {
    switch (throwerState) {
        case throwerStates.THROW_BALL:
            return throwSpeed;
        case throwerStates.GRAB_BALL:
            return 200;
        case throwerStates.EJECT_BALL:
            return util.clamped(-200 + (Date.now() - ejectStartTime) * 0.2, -200, -10);
        default:
            return 0;
    }
}

function sendSpeeds() {
    const speeds = omniMotion.calculateSpeedsFromXY(driveInput.x, driveInput.y, driveInput.w, true);

    speeds.push(getThrowerSpeed());

    const command = {speeds: speeds.map((speed) => Math.round(speed))};

    hubCom.send({type: 'message', topic: 'mainboard_command', command: command});

    isStopSent = command.speeds.every((speed) => speed === 0);
}

const commandSendInterval = setInterval(() => {
    if (!isManualControl()) {
        // Thrower must not start by itself when control is taken back from AI
        resetCommands();

        // AI does not send anything when it is not getting vision info, so it can't be trusted to stop the robot
        if (!isStopSent) {
            sendSpeeds();
        }

        return;
    }

    // Leave mainboard to other modules when nobody is using the web page
    if (controllingClient === null) {
        if (remainingStopCommandCount === 0) {
            return;
        }

        remainingStopCommandCount--;
    }

    sendSpeeds();
}, commandSendDelay);

setInterval(() => {
    const state = {
        type: 'state',
        hasMainboardFeedback: hasMainboardFeedback(),
        balls: balls,
        throwerState: throwerState,
        allowedThrowerStates: getAllowedThrowerStates(),
        ai: aiState === null ? null : {
            isManualOverride: aiState.isManualOverride === true,
            isCompetition: aiState.isCompetition === true,
            basketColour: aiState.basketColour,
            motionState: aiState.motionState
        }
    };

    wss.clients.forEach((client) => {
        if (client.readyState === WebSocket.OPEN) {
            state.isOtherClientInControl = controllingClient !== null && client !== controllingClient;

            client.send(JSON.stringify(state));
        }
    });
}, stateSendDelay);

function subscribe() {
    hubCom.send({type: 'subscribe', topics: ['mainboard_feedback', 'ai_state']});
}

// Hub does not remember its subscribers when it is restarted
setInterval(() => {
    if (!hasMainboardFeedback()) {
        subscribe();
    }
}, subscribeDelay);

subscribe();
