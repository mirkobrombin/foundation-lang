import greeting from '../examples/website/src/greeting.fn?raw';
import order from '../examples/website/src/order.fn?raw';
import orbit from '../examples/website/src/orbit.fn?raw';
import helloMain from '../examples/sdk/hello-main.fn?raw';
import orderMain from '../examples/sdk/order-main.fn?raw';
import orbitMain from '../examples/sdk/orbit-main.fn?raw';
import workflow from '../examples/sdk/workflow.fn?raw';
import channel from '../examples/sdk/channel.fn?raw';
import http from '../examples/sdk/http.fn?raw';

function program(model, main) {
    return model.replace(/^package website\.examples\n+/, '').trimEnd() + '\n\n' + main;
}

export const programs = {
    hello: program(greeting, helloMain),
    order: program(order, orderMain),
    orbit: program(orbit, orbitMain),
    workflow,
    channel,
    http,
};
