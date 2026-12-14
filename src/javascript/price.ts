const dollars = new Intl.NumberFormat('en-US', { style: 'currency', currency: 'USD' });

export function formatTotal(cents: number): string {
  return dollars.format(cents / 100);
}
