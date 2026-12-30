/* Keeps the picture of a game as sharp as the machine can draw it without getting slower.
   `steps` goes from the lightest picture to the sharpest one, `at` is the step to begin with, and `apply` shows a step.
   Give `tick` the milliseconds since the last frame, for every frame of a game that moves, and call `rest` after a new place was loaded.
   A sharper step may cost speed only as long as a frame takes less than `enough` milliseconds. Without it no speed is given away. */
export function sharp(steps, at, apply, enough = 0) {
  const MANY = 45, WAIT = 15000
  let sum = 0, count = 0, skip = 4, slow = 0, quick = 0, best = Infinity, clock = 0, again = 0, near = 0, wait = WAIT, trial = false, rose = -Infinity
  /* A step that did not hold is tried again later, and each time later than before. */
  const later = () => { again = clock + wait; wait = Math.min(wait * 2, 240000) }
  const go = to => { at = to; slow = quick = sum = count = 0; skip = 1; apply(steps[at]) }
  return {
    get step() { return steps[at] },
    rest() { sum = count = slow = quick = 0; skip = 4 },
    tick(ms) {
      clock += ms
      sum += Math.min(ms, 200)
      if (++count < MANY) return
      const mean = sum / MANY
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
      if (slow > 1 && at > 0) {
        if (clock - rose < 20000) later(); else { again = clock + 5000; wait = WAIT }
        rose = -Infinity
        go(at - 1)
      } else if (quick > 2 && at < steps.length - 1 && clock >= again) { rose = clock; go(at + 1); trial = true }
    }
  }
}
