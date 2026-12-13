import geometry from '../examples/website/src/knot.fn?raw';
import main from '../examples/knot-main.fn?raw';

export const source = geometry.replace('package website.examples', 'import std.format\nimport std.fs\nimport std.text') + '\n' + main;
