/* Keeps the picture of a game as sharp as the machine can draw it without getting slower.
   `steps` goes from the lightest picture to the sharpest one, `at` is the step to begin with, and `apply` shows a step.
   Give `tick` the milliseconds since the last frame, for every frame of a game that moves, and call `rest` after a new place was loaded.
   A sharper step may cost speed only as long as a frame takes less than `enough` milliseconds. Without it no speed is given away.
   `many` is how many frames make one measure. After three frames in a row of more than `fall` milliseconds the step is halved at once.
   `lost` is called when the lightest picture does not reach thirty frames a second for a while either. */
export function sharp(steps, at, apply, enough = 0, { many = 45, fall = Infinity, lost } = {}) {
  const WAIT = 15000
  let long = 0, sum = 0, count = 0, skip = 4, slow = 0, quick = 0, best = Infinity, clock = 0, again = 0, near = 0, wait = WAIT, trial = false, rose = -Infinity
  /* A step that did not hold is tried again later, and each time later than before. */
  const later = () => { again = clock + wait; wait = Math.min(wait * 2, 240000) }
  const go = to => { at = to; long = slow = quick = sum = count = 0; skip = 1; apply(steps[at]) }
  return {
    get step() { return steps[at] },
    rest() { long = sum = count = slow = quick = 0; skip = 4 },
    tick(ms) {
      clock += ms
      long = ms > fall ? long + 1 : 0
      if (long > 9 && !at) { long = 0; lost?.(); return }
      if (long > 2 && at) {
        trial = false; rose = -Infinity; later(); go(at >> 1); return
      }
      sum += Math.min(ms, 200)
      if (++count < many) return
      const mean = sum / many
      sum = count = 0
      /* The first frames after a change do not count. */
      if (skip) { skip--; return }
      best = Math.min(best, mean)
      /* A screen can change how often it shows a picture. After a minute the new speed is the one to keep. */
      if (mean < best * 1.25) near = clock
      else if (clock - near > 60000) { best = mean; near = clock }
      if (trial) {
        /* A sharper picture stays only when the game is as quick as before. */
        const kept = mean < enough || mean < best * 1.08
        trial = false
        if (!kept) { later(); go(at - 1); return }
      }
      slow = mean > 21 ? slow + 1 : 0
      quick = mean < enough || mean < 21 && mean < best * 1.08 ? quick + 1 : 0
      if (slow > 3 && !at && mean > 34) { slow = 0; lost?.(); return }
      if (slow > 1 && at > 0) {
        if (clock - rose < 20000) later(); else { again = clock + 5000; wait = WAIT }
        rose = -Infinity
        go(at - 1)
      } else if (quick > 2 && at < steps.length - 1 && clock >= again) { rose = clock; go(at + 1); trial = true }
    }
  }
}
