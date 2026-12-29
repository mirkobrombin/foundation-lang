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

const views = [];
const viewOf = new WeakMap();
const styles = new WeakMap();
const holdTime = 1000;

export function PageOpen(selector) {
    const container = elementAt(selector, 0);
    viewOf.get(container)?.close?.();
    const root = document.createElement('div');
    const view = { elements: new Map([[0, root]]), numbers: new WeakMap([[root, 0]]), timers: new Map() };
    container.replaceChildren(root);
    viewOf.set(container, view);
    return views.push(view) - 1;
}

export function PageCreate(number, element, tag) {
    const view = views[number], made = document.createElement(tag);
    view.elements.set(element, made);
    view.numbers.set(made, element);
}

export function PagePlace(number, element, parent, after) {
    const { elements } = views[number];
    const holder = elements.get(parent), child = elements.get(element);
    const next = after < 0 ? holder.firstElementChild : elements.get(after).nextSibling;
    if (next === child) return;
    const focused = child.contains(document.activeElement) ? document.activeElement : null;
    holder.insertBefore(child, next);
    focused?.focus({ preventScroll: true });
}

export function PageRemove(number, element) {
    const view = views[number], gone = view.elements.get(element);
    for (const inner of [gone, ...gone.querySelectorAll('*')]) view.elements.delete(view.numbers.get(inner));
    gone.remove();
}

export function PageAttribute(number, element, name, value) {
    const target = views[number].elements.get(element);
    if (name === 'style') return setStyle(target, value);
    if (name === 'value' && target.value !== undefined) {
        // Writing the same text again would move the caret.
        if (target.value !== value) target.value = value;
        if (target.localName === 'textarea') return;
    }
    target.setAttribute(name, value);
}

// Writes one property at a time, so that what a page adds on the same element stays.
function setStyle(target, value) {
    const wanted = new Map(value.split(';').filter(Boolean).map(item => {
        const colon = item.indexOf(':');
        return [item.slice(0, colon), item.slice(colon + 1)];
    }));
    for (const name of styles.get(target) ?? []) if (!wanted.has(name)) target.style.removeProperty(name);
    for (const [name, text] of wanted) target.style.setProperty(name, text);
    styles.set(target, [...wanted.keys()]);
}

export function PageRemoveAttribute(number, element, name) {
    if (name === 'style') return setStyle(views[number].elements.get(element), '');
    views[number].elements.get(element).removeAttribute(name);
}

export function PageText(number, element, value) {
    views[number].elements.get(element).textContent = value;
}

export function PageFocus(number, element) {
    const target = views[number].elements.get(element);
    if (!target || !element) return;
    if (target.getAttribute('tabindex') === '-1') {
        for (const other of target.parentElement.children) if (other.localName === 'button') other.setAttribute('tabindex', '-1');
        target.removeAttribute('tabindex');
    }
    target.focus();
}

export function PageKeep(number) {
    views[number].kept = true;
}

export function PageTimer(number, key, milliseconds) {
    const view = views[number];
    clearTimeout(view.timers.get(key));
    view.timers.set(key, setTimeout(() => {
        view.timers.delete(key);
        view.handler?.(0, 'timer', key);
    }, milliseconds));
}

// A button with the hold effect acts after it was held, not when it is pressed.
function listenHold(root, act, signal) {
    let held, timer;
    const release = () => {
        clearTimeout(timer);
        held?.classList.remove('holding');
        held = undefined;
    };
    const begin = event => {
        const button = event.target.closest?.('button[data-effect="hold"]');
        if (!button || held) return;
        held = button;
        button.classList.add('holding');
        timer = setTimeout(() => { release(); act(button); }, holdTime);
    };
    root.addEventListener('pointerdown', event => { if (event.button === 0) begin(event); }, { signal });
    root.addEventListener('keydown', event => { if ((event.key === ' ' || event.key === 'Enter') && !event.repeat) begin(event); }, { signal });
    root.addEventListener('contextmenu', event => { if (held?.contains(event.target)) event.preventDefault(); }, { signal });
    for (const name of ['pointerup', 'pointercancel', 'keyup', 'blur']) window.addEventListener(name, release, { signal });
    return release;
}

// The name of a key as a program knows it, such as "Control+Shift+z" or "Shift+ArrowLeft".
function keyName(event) {
    const { ctrlKey: control, altKey: alt, shiftKey: shift, metaKey: meta } = event;
    let { key } = event;
    const letter = [...key].length === 1, held = control || alt || meta;
    // The key AltGr writes letters, and Windows says that it is Control and Alt.
    if (letter && control && alt && event.getModifierState?.('AltGraph')) return key;
    // With another alphabet, a shortcut has the letter that is on the same key.
    if (letter && held) key = key > '~' && /^Key[A-Z]$/.test(event.code) ? event.code.slice(3).toLowerCase() : key.toLowerCase();
    const names = [['Control', control], ['Alt', alt], ['Shift', shift && (!letter || held)], ['Meta', meta]];
    return names.filter(([name, on]) => on && name !== key).map(([name]) => name + '+').join('') + key;
}

// A program can ask for this while it draws, so the pages draw again when it is done.
let redrawing = false;

export function PageRedraw() {
    if (redrawing) return;
    redrawing = true;
    queueMicrotask(() => {
        redrawing = false;
        for (const view of views) view.handler?.(0, 'draw', '');
    });
}

export function PageListen(number, handler) {
    const view = views[number], root = view.elements.get(0);
    const stop = new AbortController(), { signal } = stop;
    const numberOf = target => {
        for (let at = target; at && at !== root; at = at.parentElement) {
            const found = view.numbers.get(at);
            if (found !== undefined) return found;
        }
        return 0;
    };
    view.handler = handler;
    root.addEventListener('click', event => {
        const pressed = event.target.closest?.('button');
        if (pressed && root.contains(pressed) && pressed.dataset.effect !== 'hold') handler(numberOf(pressed), 'press', '');
    }, { signal });
    const release = listenHold(root, button => handler(numberOf(button), 'press', ''), signal);
    root.addEventListener('pointermove', event => {
        const button = event.pointerType !== 'touch' && event.target.closest?.('button[data-effect="light"]');
        if (!button) return;
        const box = button.getBoundingClientRect();
        button.style.setProperty('--x', event.clientX - box.left + 'px');
        button.style.setProperty('--y', event.clientY - box.top + 'px');
    }, { signal, passive: true });
    root.addEventListener('input', event => handler(numberOf(event.target), 'input', event.target.value), { signal });
    document.addEventListener('keydown', event => {
        if (event.isComposing || event.key === undefined) return;
        const name = keyName(event);
        // The letters that somebody writes in a field are no shortcuts.
        if ([...name].length === 1 && /^(input|textarea)$/.test(event.target.localName)) return;
        if (event.key !== 'Escape' && !root.contains(event.target)) return;
        view.kept = false;
        handler(numberOf(event.target), 'key', name);
        if (view.kept) event.preventDefault();
    }, { signal });
    // A press beside an open menu closes it. One on another component does so too, as it reaches the program.
    document.addEventListener('pointerdown', event => {
        if (!root.querySelector('.ui-menu:not([hidden])') || event.target.closest?.('.ui-menu-box')) return;
        if (!root.contains(event.target.closest('button'))) handler(0, 'press', '');
    }, { signal });
    window.matchMedia('(prefers-color-scheme: dark)')
        .addEventListener('change', event => handler(0, 'dark', String(event.matches)), { signal });
    view.close = () => {
        stop.abort();
        release();
        for (const timer of view.timers.values()) clearTimeout(timer);
        view.handler = undefined;
        dropHandler(handler);
    };
}
