import { Pay } from './checkout.fn';

const form = document.querySelector<HTMLFormElement>('#js-checkout')!;
const total = document.querySelector<HTMLInputElement>('#js-total')!;
const result = document.querySelector<HTMLOutputElement>('#js-result')!;
const state = document.querySelector<HTMLElement>('#js-state')!;
let paid = false;
form.addEventListener('submit', event => {
    event.preventDefault();
    result.value = Pay(paid, total.valueAsNumber);
    if (!paid && total.valueAsNumber > 0) {
        paid = true;
        state.textContent = 'Paid';
        state.dataset.step = 'paid';
    }
});
form.addEventListener('reset', () => {
    paid = false;
    state.textContent = 'Cart';
    state.dataset.step = 'cart';
    result.value = 'Ready for payment.';
});
for (const button of document.querySelectorAll<HTMLButtonElement>('.checkout-tabs button')) {
    button.addEventListener('click', () => {
        for (const tab of document.querySelectorAll<HTMLButtonElement>('.checkout-tabs button')) {
            const active = tab === button;
            tab.setAttribute('aria-pressed', String(active));
            document.getElementById(tab.getAttribute('aria-controls')!)!.hidden = !active;
        }
    });
}
