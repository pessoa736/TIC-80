# TypeScript

A `ts` cart is TypeScript: TIC-80 takes the types out with Sucrase and runs it
as JavaScript, so it never checks them. To have your editor check them and
complete the API, put the cart's code in a `.ts` file next to these two:

- `tic80.d.ts`: every API function, typed.
- `tsconfig.json`: plain scripts (no modules), ES2020, strict.

Then `npx tsc` checks the folder, and VS Code does it as you type.

```ts
// script: ts
let x = 96

function TIC(): void {
    if (btn(2)) x--
    if (btn(3)) x++
    cls(13)
    spr(1, x, 24, 14, 3)
}
```

Start a cart with `new ts` in the console. Type-only parts of TypeScript
(types, interfaces, `enum`, `abstract`, parameter properties) all work;
`import` and `export` do not, as in a `js` cart.
