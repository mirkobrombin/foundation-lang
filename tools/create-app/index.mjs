#!/usr/bin/env node

import { run } from '@foundation-lang/vite/create';

await run(process.argv.slice(2), { registry: true });
