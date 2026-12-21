# Writes INPUT, a JavaScript file, into OUTPUT as `static const char TsCompiler[]`,
# zero-terminated. Included by cmake/quickjs.cmake at configure time.
file(READ ${INPUT} HEX HEX)
string(LENGTH "${HEX}" SIZE)
math(EXPR SIZE "${SIZE} / 2")
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," BYTES "${HEX}")
string(REGEX REPLACE "(0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,)" "\\1\n" BYTES "${BYTES}")
file(WRITE ${OUTPUT} "// Generated from vendor/sucrase/ts2js.js (${SIZE} bytes); do not edit.\nstatic const char TsCompiler[] = {\n${BYTES}0x00};\n")
