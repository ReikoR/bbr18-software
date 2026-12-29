/**
 * Joystick is centered to the point where it is touched, so it can be used without looking at the screen.
 */
export class Joystick {
    /**
     * @param {HTMLElement} element
     */
    constructor(element) {
        this.element = element;
        this.label = element.querySelector('.joystick-label');
        this.base = element.querySelector('.joystick-base');
        this.knob = element.querySelector('.joystick-knob');

        this.isEnabled = true;
        this.isHorizontal = false;

        element.addEventListener('pointerdown', (event) => this.onPointerDown(event));
        element.addEventListener('pointermove', (event) => this.onPointerMove(event));

        // Touch can also be ended by the browser or the operating system, robot must not keep driving after that
        for (const type of ['pointerup', 'pointercancel', 'lostpointercapture']) {
            element.addEventListener(type, (event) => {
                if (event.pointerId === this.pointerId) {
                    this.release();
                }
            });
        }

        element.addEventListener('contextmenu', (event) => event.preventDefault());

        this.release();
    }

    setEnabled(isEnabled) {
        this.isEnabled = isEnabled;
        this.element.classList.toggle('disabled', !isEnabled);

        if (!isEnabled) {
            this.release();
        }
    }

    setMode(label, isHorizontal) {
        this.label.innerText = label;
        this.isHorizontal = isHorizontal;

        this.release();
    }

    /**
     * Joystick stays released until it is touched again
     */
    release() {
        this.pointerId = null;

        /** Position from -1 to 1, right is positive */
        this.x = 0;
        /** Position from -1 to 1, up is positive */
        this.y = 0;

        this.element.classList.remove('active');

        for (const style of [this.base.style, this.knob.style]) {
            style.left = '';
            style.top = '';
        }
    }

    onPointerDown(event) {
        if (!this.isEnabled || this.pointerId !== null || event.button !== 0) {
            return;
        }

        const rect = this.element.getBoundingClientRect();

        this.element.setPointerCapture(event.pointerId);
        this.element.classList.add('active');

        this.pointerId = event.pointerId;
        this.startX = event.clientX;
        this.startY = event.clientY;
        this.centerX = event.clientX - rect.left;
        this.centerY = event.clientY - rect.top;
        this.radius = this.base.offsetWidth / 2;

        this.base.style.left = this.centerX + 'px';
        this.base.style.top = this.centerY + 'px';

        this.moveKnob();
    }

    onPointerMove(event) {
        if (event.pointerId !== this.pointerId) {
            return;
        }

        const x = (event.clientX - this.startX) / this.radius;
        const y = this.isHorizontal ? 0 : -(event.clientY - this.startY) / this.radius;
        const scale = 1 / Math.max(Math.hypot(x, y), 1);

        this.x = x * scale;
        this.y = y * scale;

        this.moveKnob();
    }

    moveKnob() {
        this.knob.style.left = this.centerX + this.x * this.radius + 'px';
        this.knob.style.top = this.centerY - this.y * this.radius + 'px';
    }
}
