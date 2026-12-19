---
name: foundation
description: Write, check, prove and verify Foundation Lang programs, including Language 2 specifications and verdict reports.
---

# Working in Foundation Lang

## The verification loop

1. Read the project manifest. It selects `language 1` or `language 2`, the target, and
   the FCS profile. Do not change the language level or profile to pass a check.
2. Edit Foundation source in `.fn` files. Keep the project's language level and FCS
   profile unchanged unless the user asked for a change.
3. Run:

   ```sh
   foundationc check <project> --target <platform>
   foundationc lint <project>
   foundationc test <project>
   ```

4. For Language 2 specifications, run `foundationc check <project> --report <file>`
   and read the open obligations in the report. Each obligation names its kind, the
   available facts, and the expression to prove.
5. When a proof fails, add or strengthen an invariant, a `requires` clause, a
   `decreases` measure, or a `prove` fact. Do not weaken a contract, remove `@proved` or
   `@total`, add an `assume`, or hide a failure behind a lower FCS profile.
6. If an obligation cannot be proved, leave the code unchanged or report the open goal
   and the exact facts available. Never claim a proof that the compiler did not report
   as discharged.

## Hard rules

- Never weaken `requires` or `ensures` to make a build pass.
- Never add `assume`, `unsafe`, or an `extern c` call to silence an obligation without
  the user's explicit approval. Every `assume` needs an adjacent `// SAFETY:` comment.
- Never change `language 2` back to `language 1` or lower the FCS profile to bypass a
  diagnostic.
- Every `unsafe` block needs an immediately preceding `// SAFETY:` comment with one of
  the categories `bounds`, `alignment`, `lifetime`, `exclusivity`, `initialization`,
  `abi`, `platform`, or `invariant`, followed by a concrete justification.
- Keep Language 1 compatibility: do not change the semantics or ABI of Language 1 code.
- Report the exact compiler command, exit status, and open obligations in your summary.

## Supported specification surface (kernel 1)

- `@proved`, `@total`, `requires`, `ensures`, `invariant`, `decreases`, `prove`,
  `assume`, and single-expression `spec fn` declarations.
- Integer bounds, index bounds, division non-zero, loop invariants and measures, call
  preconditions, and postconditions proved through linear arithmetic and boolean case
  splitting.
- If the compiler reports `FDN2612`, the expression is outside kernel 1. Rewrite it in
  the supported subset or report it as not verified.

## Useful commands

- `foundationc version` prints the toolchain version.
- `foundationc check <input> --report verdict.json` writes `foundation.verdict/v1`.
- `foundationc build <project> -o <exe> --report verdict.json` builds and reports.
- `foundationc package resolve <project>` refreshes the lock after manifest changes.
