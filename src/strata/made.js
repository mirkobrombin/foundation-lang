import { mount } from './scene.js';
import { land, walk } from './walk.js';

const page = document.querySelector('.strata-page');
const tell = mount(page.querySelector('.stage'));
tell({ page: 1 });
walk(page, tell);
land(page);
