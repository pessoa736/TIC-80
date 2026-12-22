# Writes INPUT into OUTPUT as `static const char NAME[]`, zero-terminated, at
# configure time: the C compiler (studio/ccompile.c) embeds the cart's
# tic80.h and tic80.c this way.
function(tic80_embed_text INPUT OUTPUT NAME)
    file(READ ${INPUT} HEX HEX)
    string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," BYTES "${HEX}")
    string(REGEX REPLACE "(0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,0x..,)" "\\1\n" BYTES "${BYTES}")
    file(WRITE ${OUTPUT}.tmp "// Generated from ${INPUT}; do not edit.\nstatic const char ${NAME}[] = {\n${BYTES}0x00};\n")
    # rewritten only when it changes, so nothing rebuilds for nothing
    configure_file(${OUTPUT}.tmp ${OUTPUT} COPYONLY)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${INPUT})
endfunction()
