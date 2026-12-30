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
let rows = 0;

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
    if (child.dataset.now === 'true') pointTo(child);
    if (codes.has(child)) showCode(child);
    if (child.classList.contains('ui-menu')) queueMicrotask(() => fitMenu(child));
    focused?.focus({ preventScroll: true });
}

// Keeps an open menu inside the window: to the side, and above its button when there is no room under it.
function fitMenu(menu) {
    if (menu.hidden || !menu.isConnected) return;
    menu.style.translate = '';
    const button = menu.parentElement.getBoundingClientRect(), { offsetWidth: wide, offsetHeight: tall } = menu;
    const left = button.left + menu.offsetLeft, top = button.top + menu.offsetTop;
    const x = Math.max(8, Math.min(document.documentElement.clientWidth - wide - 8, left));
    let y = top;
    if (button.top < innerHeight && button.bottom > 0 && top + tall > innerHeight - 8) {
        const above = button.top - (top - button.bottom) - tall;
        y = above >= 8 ? above : Math.max(8, innerHeight - tall - 8);
    }
    if (x !== left || y !== top) menu.style.translate = `${x - left}px ${y - top}px`;
}

// A long list has the focus itself, and says which of its rows the keyboard is on.
function pointTo(row) {
    row.id ||= `ui-row-${++rows}`;
    row.parentElement.setAttribute('aria-activedescendant', row.id);
}

const rowTall = list => {
    const row = list.querySelector(':scope > [data-now]');
    return row ? parseFloat(getComputedStyle(row).height) : 0;
};

// Puts a row of a long list first in sight.
export function PageScroll(number, element, row) {
    const list = views[number].elements.get(element);
    list.scrollTop = row * rowTall(list);
}

export function PageRemove(number, element) {
    const view = views[number], gone = view.elements.get(element);
    if (gone.dataset.now === 'true') gone.parentElement.removeAttribute('aria-activedescendant');
    for (const inner of [gone, ...gone.querySelectorAll('*')]) view.elements.delete(view.numbers.get(inner));
    gone.remove();
}

export function PageAttribute(number, element, name, value) {
    const target = views[number].elements.get(element);
    if (name === 'style') return setStyle(target, value);
    if (name === 'data-code') {
        const marks = codes.get(target) ?? {};
        marks.parts = Int32Array.from(value.split(' ').slice(0, -1), Number);
        codes.set(target, marks);
        return showCode(target);
    }
    if (name === 'value' && target.value !== undefined) {
        // Writing the same text again would move the caret.
        if (target.value !== value) target.value = value;
        if (target.localName === 'textarea') return;
    }
    target.setAttribute(name, value);
    if (name === 'data-now' && value === 'true' && target.parentElement) pointTo(target);
}

// A field for a program is a text area with letters that nobody sees, and under it the lines in sight
// with their colors and their numbers.
const codes = new WeakMap(), utf8 = new TextEncoder(), words = new TextDecoder();

function showCode(area) {
    if (!area.parentElement) return;
    const marks = codes.get(area);
    if (!marks.shown) {
        const shown = document.createElement('div');
        shown.className = 'ui-code-shown';
        shown.ariaHidden = 'true';
        marks.numbers = shown.appendChild(document.createElement('div'));
        marks.lines = shown.appendChild(document.createElement('pre'));
        marks.shown = shown;
        area.after(shown);
        area.addEventListener('scroll', () => showCode(area), { passive: true });
        area.addEventListener('keydown', event => codeKey(area, event));
        area.addEventListener('input', () => { marks.passes = false; });
        area.addEventListener('focus', () => { marks.passes = area.matches(':focus-visible') && !marks.pressed; });
        area.addEventListener('pointerdown', () => { marks.pressed = true; });
        area.addEventListener('pointerup', () => { marks.pressed = false; });
    }
    const { value } = area, tall = parseFloat(getComputedStyle(area).lineHeight) || 21.6;
    const first = Math.max(0, Math.floor(area.scrollTop / tall) - 4), many = Math.ceil((area.clientHeight || 600) / tall) + 8;
    let start = 0, line = 0, numbers = '';
    for (; line < first; line++) start = value.indexOf('\n', start) + 1;
    let end = start;
    for (let count = 0; count < many && end <= value.length; count++) {
        numbers += `${++line}\n`;
        const next = value.indexOf('\n', end);
        end = next < 0 ? value.length + 1 : next + 1;
    }
    const bytes = utf8.encode(value), plain = bytes.length === value.length;
    const from = plain ? start : utf8.encode(value.slice(0, start)).length;
    const to = plain ? Math.min(end, value.length) : utf8.encode(value.slice(0, end)).length;
    const pieces = [], piece = (low, high, kind) => {
        if (low >= high) return;
        const text = words.decode(bytes.subarray(low, high));
        if (!kind) return pieces.push(text);
        const part = document.createElement('span');
        part.className = ['', 'ui-word', 'ui-quote', 'ui-number', 'ui-comment'][kind];
        part.textContent = text;
        pieces.push(part);
    };
    let at = from;
    const { parts } = marks;
    let low = 0, high = parts.length / 3;
    while (low < high) {
        const middle = (low + high) >> 1;
        if (parts[middle * 3 + 1] <= from) low = middle + 1; else high = middle;
    }
    for (let part = low * 3; part < parts.length && parts[part] < to; part += 3) {
        const begin = Math.max(parts[part], from), stop = Math.min(parts[part + 1], to);
        piece(at, begin, 0);
        piece(begin, stop, parts[part + 2]);
        at = Math.max(at, stop);
    }
    piece(at, to, 0);
    marks.lines.replaceChildren(...pieces);
    marks.numbers.textContent = numbers;
    const down = first * tall - area.scrollTop;
    marks.numbers.style.translate = `0 ${down}px`;
    marks.lines.style.translate = `${-area.scrollLeft}px ${down}px`;
}

// Tab writes spaces or moves the chosen lines, and Enter begins the next line under this one. After
// Escape, and before somebody writes, Tab goes on to the next component.
function codeKey(area, event) {
    const marks = codes.get(area), { key, shiftKey: back } = event;
    if (event.isComposing || event.ctrlKey || event.altKey || event.metaKey || key === 'Shift') return;
    if (key === 'Escape') {
        if (!marks.passes) event.stopPropagation();
        marks.passes = true;
        return;
    }
    const passes = marks.passes, { value, selectionStart: from, selectionEnd: to } = area;
    if (key === 'Tab' && passes) return;
    marks.passes = false;
    if (key !== 'Tab' && key !== 'Enter') return;
    event.preventDefault();
    event.stopPropagation();
    const start = value.lastIndexOf('\n', from - 1) + 1, write = text => {
        // This keeps what somebody can undo.
        if (!document.execCommand(text ? 'insertText' : 'delete', false, text)) {
            area.setRangeText(text, area.selectionStart, area.selectionEnd, 'end');
            area.dispatchEvent(new Event('input', { bubbles: true }));
        }
    };
    if (key === 'Enter') return write('\n' + /^ */.exec(value.slice(start, from))[0] + (/[{([:]/.test(value[from - 1] ?? '') && from > start ? '    ' : ''));
    const lines = value.slice(start, to);
    if (!back && !value.slice(from, to).includes('\n')) return write('    ');
    const fresh = back ? lines.replace(/^ {1,4}/gm, '') : lines.replace(/^(?=.)/gm, '    ');
    if (fresh === lines) return;
    area.setSelectionRange(start, to);
    write(fresh);
    if (from !== to) area.setSelectionRange(start, start + fresh.length);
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
    const target = views[number].elements.get(element);
    target.removeAttribute(name);
    if (name === 'hidden' && target.classList.contains('ui-menu')) queueMicrotask(() => fitMenu(target));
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

export function PageArea(number, element) {
    const found = element && views[number].elements.get(element);
    if (!found) return '';
    const box = found.getBoundingClientRect();
    return `${Math.round(box.left + scrollX)}, ${Math.round(box.top + scrollY)}, ${Math.round(box.width)} by ${Math.round(box.height)}`;
}

export function PageFrame(number) {
    const view = views[number];
    view.frame ??= requestAnimationFrame(now => {
        view.frame = undefined;
        const passed = now - (view.drawn ?? now - 16);
        view.drawn = passed < 100 ? now : now - 16;
        view.handler?.(0, 'frame', String(Math.max(1, Math.round(Math.min(passed, 100)))));
        if (view.frame === undefined) view.drawn = undefined;
    });
}

// A build that makes the HTML ahead of time has no window.
const calm = globalThis.window?.matchMedia('(prefers-reduced-motion: reduce)') ?? Object.assign(new EventTarget(), { matches: false });

// The way of the spring of a program, as an easing.
const springs = (() => {
    const steps = [];
    let at = 0, speed = 0;
    for (let time = 0; time <= 480; ++time) {
        if (time % 20 === 0) steps.push(at.toFixed(4));
        speed += ((1 - at) * 320 - speed * 25) * .001;
        at += speed * .001;
    }
    return `linear(${steps.join(',')},1)`;
})();

// Remembers where the elements are that can slide, and slides them after the change.
export function PageGlide(number, begins) {
    const view = views[number], root = view.elements.get(0);
    const all = [...root.querySelectorAll('[data-glide]')].map(holder => [holder, holder.getBoundingClientRect()]);
    if (begins) {
        view.places = new Map();
        for (const [holder, around] of all) {
            view.places.set(holder, undefined);
            for (const child of holder.children) {
                const box = child.getBoundingClientRect();
                view.places.set(child, [box.left - around.left, box.top - around.top]);
            }
        }
        return;
    }
    const { places } = view, moves = [];
    view.places = undefined;
    for (const [holder, around] of all) {
        if (!places.has(holder)) continue;
        for (const child of holder.children) {
            const was = places.get(child);
            if (!was) { moves.push([child]); continue; }
            view.slides ??= new WeakMap();
            // An element that is still on its way is measured where it is going. When that is the same
            // place, it goes on from where it was.
            const slide = view.slides.get(child), passed = slide?.way.currentTime;
            slide?.way.cancel();
            const box = child.getBoundingClientRect();
            const home = [box.left - around.left, box.top - around.top];
            const x = was[0] - home[0], y = was[1] - home[1];
            if (passed < 480 && Math.hypot(slide.home[0] - home[0], slide.home[1] - home[1]) <= .5) moves.push([child, ...slide.from, home, passed]);
            else if (Math.abs(x) > .5 || Math.abs(y) > .5) moves.push([child, x, y, home, 0]);
        }
    }
    for (const [child, x, y, home, passed] of moves) {
        if (x === undefined) child.animate([{ opacity: 0, translate: '0 10px' }, { opacity: 1, translate: '0 0' }], { duration: 220, easing: 'ease' });
        else {
            const way = child.animate([{ translate: `${x}px ${y}px` }, { translate: '0 0' }], { duration: 480, easing: springs });
            way.currentTime = passed;
            view.slides.set(child, { way, home, from: [x, y] });
        }
    }
}

// The effects of a button that somebody pressed.
function showWave(button, event) {
    const box = button.getBoundingClientRect(), ring = document.createElement('i');
    const inside = event.detail > 0;
    ring.className = 'ui-wave';
    ring.ariaHidden = 'true';
    ring.style.setProperty('--at-x', `${inside ? event.clientX - box.left : box.width / 2}px`);
    ring.style.setProperty('--at-y', `${inside ? event.clientY - box.top : box.height / 2}px`);
    ring.style.setProperty('--reach', `${Math.hypot(box.width, box.height) * 2.1}px`);
    button.append(ring);
    ring.addEventListener('animationend', event => { if (event.target === ring && !event.pseudoElement) ring.remove(); });
}

function showBurst(button) {
    const box = button.getBoundingClientRect(), color = getComputedStyle(button).getPropertyValue('--fill');
    for (let index = 0; index < 26; ++index) {
        const piece = document.createElement('i'), angle = index / 26 * Math.PI * 2;
        const reach = 90 + Math.random() * 130, size = 8 + Math.random() * 16, x = Math.cos(angle), y = Math.sin(angle);
        piece.ariaHidden = 'true';
        piece.style.cssText = `position:fixed;z-index:2147483647;pointer-events:none;margin:${-size / 2}px;width:${size}px;height:${size}px;` +
            `left:${box.left + box.width * (.5 + x * .4)}px;top:${box.top + box.height * (.5 + y * .3)}px;background:${index % 3 ? color : '#fff'}`;
        document.body.append(piece);
        piece.animate([
            { transform: 'scale(.4)', opacity: 1 },
            { transform: `translate(${x * reach}px, ${y * reach - 30}px) rotate(${Math.random() * 300}deg)`, opacity: 1, offset: .55 },
            { transform: `translate(${x * reach * 1.1}px, ${y * reach + 110}px) rotate(${Math.random() * 600}deg) scale(.5)`, opacity: 0 },
        ], { duration: 800 + Math.random() * 200, easing: 'cubic-bezier(.12,.7,.4,1)' }).finished.finally(() => piece.remove());
    }
}

// Folds the text from before the press away, and the new one in.
function showFold(button, before) {
    if (button.textContent === before) return;
    const old = document.createElement('i'), turned = angle => ({ transform: `perspective(500px) rotateX(${angle}deg)` });
    old.className = 'ui-was';
    old.ariaHidden = 'true';
    old.textContent = before;
    button.append(old);
    button.dataset.folds = '';
    button.animate([turned(0), turned(-90)], { duration: 170, easing: 'ease-in' }).finished.finally(() => {
        old.remove();
        delete button.dataset.folds;
        button.animate([turned(90), { ...turned(-12), offset: .7 }, turned(0)], { duration: 340, easing: 'ease-out' });
    });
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

// Shows what a component explains when the pointer or the keyboard rests on it.
function listenTip(root, signal) {
    let about, timer, shown;
    const hide = () => {
        clearTimeout(timer);
        shown?.remove();
        about = shown = undefined;
    };
    const show = () => {
        if (!about.isConnected) return hide();
        shown = document.createElement('div');
        shown.className = 'ui-tip';
        shown.setAttribute('aria-hidden', 'true');
        shown.textContent = about.dataset.tip;
        root.append(shown);
        const near = about.getBoundingClientRect(), own = shown.getBoundingClientRect();
        const left = near.left + near.width / 2 - own.width / 2, under = near.bottom + 8;
        shown.style.left = `${Math.max(8, Math.min(document.documentElement.clientWidth - own.width - 8, left))}px`;
        shown.style.top = `${under + own.height > innerHeight ? near.top - own.height - 8 : under}px`;
    };
    const aim = next => {
        if (next === about) return;
        hide();
        about = next;
        if (about) timer = setTimeout(show, 500);
    };
    const find = event => event.target.closest?.('[data-tip]') ?? undefined;
    root.addEventListener('pointerover', event => { if (event.pointerType !== 'touch') aim(find(event)); }, { signal });
    root.addEventListener('pointerleave', hide, { signal });
    root.addEventListener('pointerdown', () => { clearTimeout(timer); shown?.remove(); shown = undefined; }, { signal });
    root.addEventListener('focusin', event => { if (event.target.matches(':focus-visible')) aim(find(event)); }, { signal });
    root.addEventListener('focusout', hide, { signal });
    window.addEventListener('scroll', hide, { signal, capture: true, passive: true });
    document.addEventListener('keydown', event => {
        if (event.key !== 'Escape' || !shown) return;
        shown.remove();
        shown = undefined;
        event.stopImmediatePropagation();
    }, { signal, capture: true });
    return hide;
}

// A finger that begins to scroll on a slider leaves its value alone. The browser moves it as soon as the finger is down.
function listenSlide(root, signal) {
    let slider, value;
    root.addEventListener('pointerdown', event => {
        slider = event.pointerType === 'touch' ? event.target.closest?.('input[type="range"]') : undefined;
        value = slider?.value;
    }, { signal, capture: true });
    window.addEventListener('pointerup', () => { slider = undefined; }, { signal });
    window.addEventListener('pointercancel', () => {
        const moved = slider;
        slider = undefined;
        if (!moved?.isConnected || moved.value === value) return;
        moved.value = value;
        moved.dispatchEvent(new Event('input', { bubbles: true }));
    }, { signal });
}

// Somebody pulls a number to the side, or presses it to write in it.
function listenPull(root, act, signal) {
    let pulled, from, steps;
    const over = event => {
        const field = event.target.closest?.('input[data-number]');
        return field && field !== document.activeElement ? field : undefined;
    };
    root.addEventListener('mousedown', event => { if (event.button === 0 && over(event)) event.preventDefault(); }, { signal });
    root.addEventListener('pointerdown', event => {
        pulled = event.button === 0 ? over(event) : undefined;
        from = event.clientX;
        steps = 0;
    }, { signal });
    window.addEventListener('pointermove', event => {
        if (!pulled) return;
        const wanted = Math.round((event.clientX - from) / 4), more = wanted - steps;
        if (!more) return;
        steps = wanted;
        act(pulled, String(more));
    }, { signal });
    window.addEventListener('pointerup', () => {
        if (pulled && !steps) { pulled.focus(); pulled.select(); }
        pulled = undefined;
    }, { signal });
    window.addEventListener('pointercancel', () => { pulled = undefined; }, { signal });
}

// Somebody drags a component that has data-drag to one that has data-drop: a pointer takes it when it
// moves, and a finger when it rests on it first.
function listenDrag(root, act, signal) {
    let taken, ghost, over, timer, start, dropped = false;
    const place = event => { ghost.style.translate = `${event.clientX - start.x}px ${event.clientY - start.y}px`; };
    const reach = next => {
        if (over === next) return;
        over?.removeAttribute('data-over');
        over = next;
        over?.setAttribute('data-over', '');
    };
    const lift = event => {
        const box = taken.getBoundingClientRect();
        ghost = taken.cloneNode(true);
        ghost.removeAttribute('id');
        ghost.classList.add('ui-taken');
        Object.assign(ghost.style, { left: `${box.left}px`, top: `${box.top}px`, width: `${box.width}px`, height: `${box.height}px` });
        root.append(ghost);
        place(event);
        navigator.vibrate?.(10);
    };
    const stop = () => {
        clearTimeout(timer);
        if (ghost) dropped = true;
        ghost?.remove();
        reach(undefined);
        taken = ghost = undefined;
    };
    root.addEventListener('pointerdown', event => {
        stop();
        dropped = false;
        taken = event.button === 0 ? event.target.closest?.('[data-drag]') : undefined;
        if (!taken) return;
        start = { x: event.clientX, y: event.clientY };
        if (event.pointerType === 'touch') timer = setTimeout(() => lift(event), 350);
    }, { signal });
    window.addEventListener('pointermove', event => {
        if (!taken) return;
        const far = Math.abs(event.clientX - start.x) + Math.abs(event.clientY - start.y) > 6;
        if (!ghost) {
            if (!far) return;
            if (event.pointerType === 'touch') return stop();
            lift(event);
        }
        place(event);
        const found = document.elementFromPoint(event.clientX, event.clientY)?.closest('[data-drop]');
        reach(found && root.contains(found) && found !== taken ? found : undefined);
        const list = document.elementFromPoint(event.clientX, event.clientY)?.closest('.ui-long');
        if (!list) return;
        const box = list.getBoundingClientRect();
        if (event.clientY < box.top + 48) list.scrollTop -= 8;
        if (event.clientY > box.bottom - 48) list.scrollTop += 8;
    }, { signal });
    window.addEventListener('pointerup', () => {
        const target = ghost && over, value = taken?.dataset.drag;
        stop();
        if (target) act(target, value);
    }, { signal });
    window.addEventListener('pointercancel', stop, { signal });
    window.addEventListener('keydown', event => { if (ghost && event.key === 'Escape') { stop(); event.stopPropagation(); } }, { signal, capture: true });
    // The page does not move under a finger that drags, and what was dropped is not pressed too.
    root.addEventListener('touchmove', event => { if (ghost) event.preventDefault(); }, { signal, passive: false });
    root.addEventListener('contextmenu', event => { if (ghost) event.preventDefault(); }, { signal });
    root.addEventListener('click', event => {
        // A click of the keyboard has no count.
        if (dropped && event.detail) event.stopImmediatePropagation();
        dropped = false;
    }, { signal, capture: true });
    return stop;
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
    // While the tools of the package choose a part, the program does not see the press.
    root.addEventListener('click', event => {
        if (root.dataset.tools !== 'pick' || event.target.closest('.ui-tools')) return;
        event.preventDefault();
        event.stopImmediatePropagation();
        handler(numberOf(event.target), 'press', '');
    }, { signal, capture: true });
    root.addEventListener('click', event => {
        const pressed = event.target.closest?.('button, [data-now]');
        if (!pressed || !root.contains(pressed) || pressed.dataset.effect === 'hold') return;
        const { effect } = pressed.dataset, before = pressed.textContent;
        handler(numberOf(pressed), 'press', '');
        if (calm.matches || !pressed.isConnected) return;
        if (effect === 'wave') showWave(pressed, event);
        if (effect === 'burst') showBurst(pressed);
        if (effect === 'fold') showFold(pressed, before);
    }, { signal });
    const drop = listenDrag(root, (target, value) => handler(numberOf(target), 'drop', value), signal);
    const quiet = listenTip(root, signal);
    listenSlide(root, signal);
    listenPull(root, (field, steps) => handler(numberOf(field), 'step', steps), signal);
    const release = listenHold(root, button => handler(numberOf(button), 'press', ''), signal);
    root.addEventListener('pointermove', event => {
        const button = event.pointerType !== 'touch' && event.target.closest?.('button[data-effect="light"]');
        if (!button) return;
        const box = button.getBoundingClientRect();
        button.style.setProperty('--x', event.clientX - box.left + 'px');
        button.style.setProperty('--y', event.clientY - box.top + 'px');
    }, { signal, passive: true });
    // The program draws the rows of a long list that are near those in sight.
    const first = new WeakMap();
    root.addEventListener('scroll', event => {
        const list = event.target, tall = view.numbers.has(list) && rowTall(list);
        if (!tall) return;
        const row = Math.floor(list.scrollTop / tall + .01);
        if (first.get(list) === row) return;
        first.set(list, row);
        handler(numberOf(list), 'scroll', String(row));
    }, { signal, capture: true, passive: true });
    root.addEventListener('input', event => handler(numberOf(event.target), 'input', event.target.value), { signal });
    document.addEventListener('keydown', event => {
        if (event.isComposing || event.key === undefined) return;
        const name = keyName(event);
        // The letters that somebody writes in a field are no shortcuts.
        if ([...name].length === 1 && /^(input|textarea)$/.test(event.target.localName)) return;
        const tools = event.key === 'F9' && root.dataset.tools;
        if (event.key !== 'Escape' && !tools && !root.contains(event.target)) return;
        view.kept = false;
        handler(numberOf(event.target), 'key', name);
        if (view.kept) event.preventDefault();
    }, { signal });
    // A press beside an open menu closes it. One on another component does so too, as it reaches the program.
    document.addEventListener('pointerdown', event => {
        if (!root.querySelector('.ui-menu:not([hidden])') || event.target.closest?.('.ui-menu-box')) return;
        if (!root.contains(event.target.closest('button'))) handler(0, 'press', '');
    }, { signal });
    window.addEventListener('resize', () => root.querySelectorAll('.ui-menu').forEach(fitMenu), { signal });
    window.matchMedia('(prefers-color-scheme: dark)')
        .addEventListener('change', event => handler(0, 'dark', String(event.matches)), { signal });
    calm.addEventListener('change', event => handler(0, 'calm', String(event.matches)), { signal });
    view.close = () => {
        stop.abort();
        release();
        quiet();
        drop();
        for (const timer of view.timers.values()) clearTimeout(timer);
        if (view.frame !== undefined) cancelAnimationFrame(view.frame);
        view.handler = undefined;
        dropHandler(handler);
    };
}
