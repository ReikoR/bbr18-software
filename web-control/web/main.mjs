import {WebsocketManager} from './websocket-manager.mjs';
import {getDriveInput, releaseJoysticks, renderState, runGui} from './gui.mjs';

const inputSendDelay = 50;
const connectionTimeout = 1000;

const wsManager = new WebsocketManager();

let lastStateTime = -Infinity;

function sendDriveInput() {
    const {x, y, w} = getDriveInput();

    wsManager.send({type: 'drive', x, y, w});
}

wsManager.on('message', (event) => {
    lastStateTime = performance.now();

    renderState(JSON.parse(event.data));
});

runGui((info) => wsManager.send(info));

setInterval(() => {
    // Socket can stay open for a long time after the connection is actually lost
    if (performance.now() - lastStateTime > connectionTimeout) {
        renderState(null);
    }

    // Has to be sent all the time, server stops the robot when it does not get any input
    sendDriveInput();
}, inputSendDelay);

document.addEventListener('visibilitychange', () => {
    if (document.hidden) {
        releaseJoysticks();
        sendDriveInput();
    }
});
