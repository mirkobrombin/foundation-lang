const number = new Intl.NumberFormat();

export function formatCount(count: number): string {
  return number.format(count);
}
