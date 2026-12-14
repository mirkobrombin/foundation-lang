import { InstallAnnouncements, MotionChanged, ScheduleAnnouncements } from './announcements.fn';

const ribbon = document.querySelector('.announcements');
const motion = matchMedia('(prefers-reduced-motion: reduce)');
let timer = 0;

export function getTimer() { return timer; }
export function setTimer(value) { timer = value; }

export function announcementBlocked() {
    return document.hidden || ribbon.matches(':hover, :focus-within');
}

motion.addEventListener('change', () => MotionChanged(motion.matches));
document.addEventListener('visibilitychange', ScheduleAnnouncements);
for (const event of ['pointerenter', 'pointerleave', 'focusin', 'focusout']) {
    ribbon.addEventListener(event, () => queueMicrotask(ScheduleAnnouncements));
}

InstallAnnouncements(motion.matches);
