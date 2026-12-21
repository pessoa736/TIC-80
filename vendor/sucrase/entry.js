// The one function TIC-80 calls: TypeScript in, JavaScript out, every line
// where it was (Sucrase strips types without moving code), so an error in
// the cart names the line the editor shows. Modern syntax stays as it is:
// QuickJS runs it.
import { transform } from "sucrase";

globalThis.__ts2js = (source) =>
    transform(source, { transforms: ["typescript"], disableESTransforms: true }).code;
