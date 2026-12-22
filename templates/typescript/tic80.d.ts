// TIC-80's API for a `// script: ts` cart, for the editor's completion and
// type checks. TIC-80 itself does not read this file: it takes the types out
// and runs the cart (src/api/ts.c). tests/ts.c checks that every function of
// the API (TIC_API_LIST in src/api.h) is declared here.

/** A palette index, 0 to 15. */
type Color = number;

/** Colors drawn as transparent: one index, or several. */
type ColorKey = number | number[];

// The cart defines TIC, and BOOT, SCN(scanline), BDR(row) and MENU(index) if
// it wants them; they are not declared here, since a declaration and the
// cart's own function would clash.

// drawing
declare function cls(color?: Color): void;
declare function pix(x: number, y: number, color: Color): void;
declare function pix(x: number, y: number): Color;
declare function line(x0: number, y0: number, x1: number, y1: number, color: Color): void;
declare function rect(x: number, y: number, w: number, h: number, color: Color): void;
declare function rectb(x: number, y: number, w: number, h: number, color: Color): void;
declare function rrect(x: number, y: number, w: number, h: number, color: Color, radius?: number, exponent?: number): void;
declare function rrectb(x: number, y: number, w: number, h: number, color: Color, radius?: number, exponent?: number): void;
declare function circ(x: number, y: number, radius: number, color: Color): void;
declare function circb(x: number, y: number, radius: number, color: Color): void;
declare function elli(x: number, y: number, a: number, b: number, color: Color): void;
declare function ellib(x: number, y: number, a: number, b: number, color: Color): void;
declare function tri(x1: number, y1: number, x2: number, y2: number, x3: number, y3: number, color: Color): void;
declare function trib(x1: number, y1: number, x2: number, y2: number, x3: number, y3: number, color: Color): void;
declare function ttri(
    x1: number, y1: number, x2: number, y2: number, x3: number, y3: number,
    u1: number, v1: number, u2: number, v2: number, u3: number, v3: number,
    texsrc?: number, chromakey?: ColorKey, z1?: number, z2?: number, z3?: number): void;
declare function paint(x: number, y: number, color: Color, bordercolor?: Color): void;
declare function clip(x: number, y: number, width: number, height: number): void;
declare function clip(): void;
declare function spr(id: number, x: number, y: number, colorkey?: ColorKey, scale?: number, flip?: number, rotate?: number, w?: number, h?: number): void;
declare function map(
    x?: number, y?: number, w?: number, h?: number, sx?: number, sy?: number, colorkey?: ColorKey, scale?: number,
    remap?: (tile: number, x: number, y: number) => number | [tile: number, flip?: number, rotate?: number]): void;
/** Returns the width of the text in pixels. */
declare function print(text: unknown, x?: number, y?: number, color?: Color, fixed?: boolean, scale?: number, smallfont?: boolean): number;
/** Returns the width of the text in pixels. */
declare function font(text: unknown, x: number, y: number, chromakey: ColorKey, char_width: number, char_height: number, fixed?: boolean, scale?: number, alt?: boolean): number;
declare function vbank(bank: number): number;
declare function vbank(): number;

// input
/** With no id, every button as a bit mask. */
declare function btn(): number;
declare function btn(id: number): boolean;
declare function btnp(): number;
declare function btnp(id: number, hold?: number, period?: number): boolean;
declare function btnr(): number;
declare function btnr(id: number): boolean;
declare function key(code?: number): boolean;
declare function keyp(code?: number, hold?: number, period?: number): boolean;
declare function keyr(code?: number): boolean;
declare function mouse(): [x: number, y: number, left: boolean, middle: boolean, right: boolean, scrollx: number, scrolly: number];

// sound
declare function sfx(id: number, note?: number | string, duration?: number, channel?: number, volume?: number | [left: number, right: number], speed?: number): void;
declare function music(track?: number, frame?: number, row?: number, loop?: boolean, sustain?: boolean, tempo?: number, speed?: number): void;
declare function fft(start_freq: number, end_freq?: number): number;
declare function ffts(start_freq: number, end_freq?: number): number;
declare function fftr(start_freq: number, end_freq?: number): number;
declare function fftrs(start_freq: number, end_freq?: number): number;
declare function vqt(bin: number): number;
declare function vqts(bin: number): number;
declare function vqtr(bin: number): number;
declare function vqtrs(bin: number): number;
declare function vqtw(bin: number): number;
declare function vqtsw(bin: number): number;
declare function vqtrw(bin: number): number;
declare function vqtrsw(bin: number): number;

// map and sprite flags
declare function mget(x: number, y: number): number;
declare function mset(x: number, y: number, tile_id: number): void;
declare function fget(sprite_id: number, flag: number): boolean;
declare function fset(sprite_id: number, flag: number, bool: boolean): void;

// memory
declare function peek(addr: number, bits?: number): number;
declare function poke(addr: number, value: number, bits?: number): void;
declare function peek1(addr: number): number;
declare function poke1(addr: number, value: number): void;
declare function peek2(addr: number): number;
declare function poke2(addr: number, value: number): void;
declare function peek4(addr: number): number;
declare function poke4(addr: number, value: number): void;
declare function memcpy(dest: number, source: number, size: number): void;
declare function memset(dest: number, value: number, size: number): void;
declare function pmem(index: number, value: number): number;
declare function pmem(index: number): number;
declare function sync(mask?: number, bank?: number, tocart?: boolean): void;

// system
declare function trace(message: unknown, color?: Color): void;

/** This fork: the text of a file of the cart, by its name with the extension ("levels.txt"), or undefined. */
declare function readFile(name: string): string | undefined;
/** Milliseconds since the cart started. */
declare function time(): number;
/** Seconds since 1 January 1970. */
declare function tstamp(): number;
declare function exit(): void;
declare function reset(): void;

/**
 * This fork's vVPU: count vectors of dim floats, in its own 64 KB RAM. A vector is a batch of one,
 * a matrix a batch whose vectors are its rows. N is the dimension, for reading the code.
 */
// The draw and map functions take a Vec where they take x and y; a batch
// of vectors draws at each, where a function takes one point.
declare function pix(p: Vec, color: Color): void;
declare function pix(p: Vec): Color;
declare function line(p0: Vec, p1: Vec, color: Color): void;
declare function rect(p: Vec, w: number, h: number, color: Color): void;
declare function rectb(p: Vec, w: number, h: number, color: Color): void;
declare function circ(p: Vec, radius: number, color: Color): void;
declare function circb(p: Vec, radius: number, color: Color): void;
declare function elli(p: Vec, a: number, b: number, color: Color): void;
declare function ellib(p: Vec, a: number, b: number, color: Color): void;
declare function tri(p1: Vec, p2: Vec, p3: Vec, color: Color): void;
declare function trib(p1: Vec, p2: Vec, p3: Vec, color: Color): void;
declare function clip(p: Vec, width: number, height: number): void;
declare function spr(id: number, p: Vec, colorkey?: ColorKey, scale?: number, flip?: number, rotate?: number, w?: number, h?: number): void;
declare function print(text: unknown, p: Vec, color?: Color, fixed?: boolean, scale?: number, smallfont?: boolean): number;
declare function font(text: unknown, p: Vec, chromakey: ColorKey, char_width: number, char_height: number, fixed?: boolean, scale?: number, alt?: boolean): number;
declare function mget(p: Vec): number;
declare function mset(p: Vec, tile_id: number): void;

declare class Vec<N extends number = number> {
    constructor(...components: number[]);
    constructor(components: number[] | number[][]);
    /** count vectors of dim components, each filled with fill. */
    static batch<D extends number = number>(count: number, dim: D, ...fill: number[]): Vec<D>;

    readonly count: number;
    readonly dim: N;
    /** The batch's floats, in the vVPU RAM. */
    readonly data: Float32Array;
    x: number;
    y: number;
    z: number;
    w: number;

    add(b: Vec<N> | Vec<1> | number): Vec<N>;
    sub(b: Vec<N> | Vec<1> | number): Vec<N>;
    mul(b: Vec<N> | Vec<1> | number): Vec<N>;
    div(b: Vec<N> | Vec<1> | number): Vec<N>;
    min(b: Vec<N> | Vec<1> | number): Vec<N>;
    max(b: Vec<N> | Vec<1> | number): Vec<N>;
    neg(): Vec<N>;
    floor(): Vec<N>;
    copy(): Vec<N>;
    norm(): Vec<N>;

    /** In place: this += v * k. */
    madd(v: Vec<N>, k?: number): this;
    /** In place: this += (to - this) * t. */
    lerp(to: Vec<N>, t: number): this;
    /** In place: every component into [0, size). */
    wrap(...size: number[]): this;
    wrap(size: Vec<N>): this;
    clamp(lo: number | Vec<N>, hi: number | Vec<N>): this;

    /** A number for one vector, a Vec of dim 1 for a batch. */
    dot(b: Vec<N>): number;
    dist(b: Vec<N>): number;
    len(): number;
    cross(b: Vec<N>): N extends 2 ? number : Vec<3>;
    mat<K extends number>(m: Vec<K>): Vec<K>;

    /** A component of a vector, or a vector of a batch. */
    get(i: number): number | Vec<N>;
    set(i: number, value: number | Vec<N>): this;
    toString(): string;
}
