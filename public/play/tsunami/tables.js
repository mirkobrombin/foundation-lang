// The tables under the globe. Their numbers come from the stored levels and from the files in `results`.

const time = minutes => `${Math.floor(minutes / 60)}:${String(Math.round(minutes % 60)).padStart(2, '0')}`
const plain = value => value === value ? String(value).replace(/^-/, '\u2212') : ''
const line = (cells, kind = 'td') => `<tr>${cells.map((cell, i) => i ? `<${kind}${kind === 'th' ? ' scope="col"' : ''}>${cell}</${kind}>` : `<th scope="${kind === 'th' ? 'col' : 'row'}">${cell}</th>`).join('')}</tr>`
const whole = (head, rows) => `<thead>${line(head, 'th')}</thead><tbody>${rows.map(row => line(row)).join('')}</tbody>`
export const middle = values => { const sorted = values.slice().sort((a, b) => a - b), half = sorted.length >> 1; return sorted.length % 2 ? sorted[half] : (sorted[half - 1] + sorted[half]) / 2 }

// One row for each buoy with a first wave in its record.
export function results(element, buoys, choose) {
  const seen = buoys.map((buoy, i) => ({ buoy, i, found: buoy.measured })).filter(row => row.found).sort((a, b) => a.found.arrivalRecord - b.found.arrivalRecord)
  const cm = metres => (metres * 100).toFixed(1)
  element.innerHTML = whole(['Buoy', 'Arrival measured, h:min', 'computed', 'First crest measured, cm', 'computed', 'Error', 'Error, shifted'], seen.map(({ buoy, i, found }) =>
    [`<button type="button" data-buoy="${i}">${buoy.name}</button>`, time(found.arrivalRecord), time(found.arrival), cm(found.heightRecord), cm(found.height), found.error.toFixed(2), found.shape.toFixed(2)]))
  element.onclick = event => { const which = event.target.dataset?.buoy; if (which !== undefined) choose(+which) }
  const of = pick => middle(seen.map(row => pick(row.found))), early = of(found => found.arrival - found.arrivalRecord)
  return `Medians of ${seen.length} buoys: arrival ${Math.abs(early)} min ${early < 0 ? 'early' : 'late'}, first crest ${of(found => found.height / found.heightRecord).toFixed(2)} times the measured one, error ${of(found => found.error).toFixed(2)}, error after the best shift ${of(found => found.shape).toFixed(2)}.`
}

// A CSV file as a table, with the names of the columns to show and how to write them.
export function listed(element, words, columns, keep = () => true) {
  const lines = words.trim().split('\n').filter(row => row[0] !== '#').map(row => row.split(',')), names = lines.shift()
  const rows = lines.map(row => Object.fromEntries(row.map((cell, i) => [names[i], cell]))).filter(keep)
  element.innerHTML = whole(columns.map(([head]) => head), rows.map(row => columns.map(([, pick]) => typeof pick === 'string' ? plain(row[pick]) : pick(row))))
}
