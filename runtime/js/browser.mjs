const listeners = new WeakMap();

function listen(element, type, listener, ownedHandler) {
    let events = listeners.get(element);
    if (!events) {
        events = new Map();
        listeners.set(element, events);
    }
    const previous = events.get(type);
    if (previous) {
        element.removeEventListener(type, previous.listener);
        dropHandler(previous.ownedHandler);
    }
    events.set(type, { listener, ownedHandler });
    element.addEventListener(type, listener);
}

function dropHandler(handler) {
    handler?.[Symbol.for('foundation.drop')]?.();
}

function elementAt(selector, index) {
    const element = document.querySelectorAll(selector)[index];
    if (!element) throw new RangeError('Foundation browser element index out of range');
    return element;
}

export function Count(selector) {
    return document.querySelectorAll(selector).length;
}

export function Text(selector, index) {
    return elementAt(selector, index).textContent ?? '';
}

export function SetHidden(selector, index, hidden) {
    elementAt(selector, index).hidden = hidden;
}

export function Lower(value) {
    return value.toLowerCase();
}

export function Trim(value) {
    return value.trim();
}

export function OnInput(selector, handler) {
    const element = elementAt(selector, 0);
    if (!('value' in element)) throw new TypeError('Expected an input element');
    const listener = () => handler(element.value);
    listen(element, 'input', listener);
    listener();
}

export function SetText(selector, index, value) {
    elementAt(selector, index).textContent = value;
}

export function CanCopy() {
    return Boolean(navigator.clipboard);
}

export async function CopyText(selector, handler) {
    let copied = false;
    try {
        await navigator.clipboard.writeText(Text(selector, 0));
        copied = true;
    } catch {}
    handler(copied);
}

export function OnClick(selector, handler) {
    listen(elementAt(selector, 0), 'click', () => handler());
}

const clickGroups = new Map();

export function OnClickEach(selector, handler) {
    const previous = clickGroups.get(selector);
    if (previous) {
        for (const [element, listener] of previous.listeners) {
            element.removeEventListener('click', listener);
        }
        previous.handler[Symbol.for('foundation.drop')]?.();
    }
    const group = Array.from(document.querySelectorAll(selector), (element, index) => {
        const listener = () => handler(index);
        element.addEventListener('click', listener);
        return [element, listener];
    });
    clickGroups.set(selector, { handler, listeners: group });
}

export function SetAttribute(selector, index, name, value) {
    elementAt(selector, index).setAttribute(name, value);
}

export function RemoveAttribute(selector, index, name) {
    elementAt(selector, index).removeAttribute(name);
}

export function OnSubmit(selector, field, handler) {
    const form = elementAt(selector, 0);
    listen(form, 'submit', event => {
        event.preventDefault();
        const value = new FormData(form).get(field);
        handler(typeof value === 'string' ? value : '');
    });
}

export function Attribute(selector, index, name) {
    return elementAt(selector, index).getAttribute(name) ?? '';
}

export function OnWindowEvent(event, handler) {
    listen(window, event, () => handler());
}

export function OnKey(handler) {
    listen(document, 'keydown', event => handler(event.key));
}

export function Top(selector, index) {
    return elementAt(selector, index).getBoundingClientRect().top;
}

export function After(milliseconds, handler) {
    return window.setTimeout(handler, milliseconds);
}

export function CancelTimeout(timer) {
    window.clearTimeout(timer);
}

const mediaQueries = new Map();

export function OnMedia(query, handler) {
    let media = mediaQueries.get(query);
    if (!media) {
        media = window.matchMedia(query);
        mediaQueries.set(query, media);
    }
    const listener = () => handler(media.matches);
    listen(media, 'change', listener);
    listener();
}

const copyTimers = new WeakMap();
const copyContents = new WeakMap();

export async function CopySelection(source, target, index, restore) {
    const code = elementAt(source, index);
    const button = elementAt(target, index);
    clearTimeout(copyTimers.get(button));
    if (!copyContents.has(button)) copyContents.set(button, [...button.childNodes]);
    let status = 'Copied';
    try {
        await navigator.clipboard.writeText(code.textContent ?? '');
    } catch {
        window.getSelection()?.selectAllChildren(code);
        status = 'Selected';
    }
    clearTimeout(copyTimers.get(button));
    button.textContent = status;
    copyTimers.set(button, setTimeout(() => {
        if (restore) button.textContent = restore;
        else button.replaceChildren(...copyContents.get(button));
    }, 1500));
}

export function CloneTemplate(template, container) {
    const source = elementAt(template, 0);
    if (!(source instanceof HTMLTemplateElement)) throw new TypeError('Expected a template element');
    elementAt(container, 0).append(source.content.cloneNode(true));
}

export function SetInputValue(selector, value) {
    const element = elementAt(selector, 0);
    if (!('value' in element)) throw new TypeError('Expected an input element');
    element.value = value;
}

export function Focus(selector) {
    elementAt(selector, 0).focus();
}

export function Matches(selector, index, condition) {
    return elementAt(selector, index).matches(condition);
}

export function PageHidden() {
    return document.hidden;
}

export function OnDocumentEvent(event, handler) {
    listen(document, event, () => handler(), handler);
}

export function OnElementEvent(selector, event, handler) {
    const element = elementAt(selector, 0);
    const listener = () => queueMicrotask(() => {
        if (listeners.get(element)?.get(event)?.listener === listener) handler();
    });
    listen(element, event, listener, handler);
}

const scheduledTimeouts = new Map();

export function CancelScheduledTimeout(key) {
    const pending = scheduledTimeouts.get(key);
    if (!pending) return;
    scheduledTimeouts.delete(key);
    window.clearTimeout(pending.timer);
    dropHandler(pending.handler);
}

export function ScheduleTimeout(key, milliseconds, handler) {
    CancelScheduledTimeout(key);
    const timer = window.setTimeout(() => {
        scheduledTimeouts.delete(key);
        try {
            handler();
        } finally {
            dropHandler(handler);
        }
    }, milliseconds);
    scheduledTimeouts.set(key, { timer, handler });
}

export function Clear(selector, index) {
    elementAt(selector, index).replaceChildren();
}

export function SetHash(value) {
    window.location.hash = value;
}

export function MoveRelative(selector, target, position) {
    const element = elementAt(selector, 0);
    const anchor = elementAt(target, 0);
    anchor.insertAdjacentElement(position, element);
}

export function MediaMatches(query) {
    return window.matchMedia(query).matches;
}

export function SetStyle(selector, index, name, value) {
    elementAt(selector, index).style.setProperty(name, value);
}

export function ScrollToTop() {
    window.scrollTo(0, 0);
}

export function OnSwipe(selector, handler) {
    const element = elementAt(selector, 0);
    let start;
    listen(element, 'touchstart', event => { start = event.touches[0]?.clientX; });
    listen(element, 'touchend', event => {
        const end = event.changedTouches[0]?.clientX;
        if (start !== undefined && end !== undefined) handler(end - start);
        start = undefined;
    }, handler);
}

export function AnimateTransform(selector, from, to, milliseconds, easing, handler) {
    let animation;
    try {
        animation = elementAt(selector, 0).animate({ transform: [from, to] }, { duration: milliseconds, easing });
    } catch (error) {
        dropHandler(handler);
        throw error;
    }
    const finish = () => {
        try {
            handler();
        } finally {
            dropHandler(handler);
        }
    };
    animation.finished.then(finish, finish);
}

export function ValueAsNumber(selector, index) {
    return elementAt(selector, index).valueAsNumber;
}
