cmake_minimum_required(VERSION 3.7)
project(Filters)

include(filters.cmake)

add_definitions(-fpic)

SET(LIBMUPDF_SRC
        ${CMAKE_CURRENT_SOURCE_DIR}/dec_mupdf.c
        ${CMAKE_CURRENT_SOURCE_DIR}/page_render.c
        ${CMAKE_CURRENT_SOURCE_DIR}/page_jxr.c
        ${CMAKE_CURRENT_SOURCE_DIR}/jxr_decode.c
        ${CMAKE_CURRENT_SOURCE_DIR}/mupdf_stubs.c
)

# MuPDF's fz_try is setjmp. With SUPPORT_LONGJMP=wasm, when compiling as when
# linking, and the two objects of libruntime.a that implement it, all of it
# stays in the module: the solvers export nothing for it. -Bsymbolic keeps the
# module on its own symbols when the solver has some of the same name.
#
# libmupdf-third.a has the codecs MuPDF needs (freetype, harfbuzz, openjpeg,
# libjpeg, zlib...): it comes after libmupdf.a on the link line. The two
# archives of jxrlib are for the JPEG XR pictures (page_jxr.c).
SET(LIBMUPDF_LIBS
        ${CMAKE_CURRENT_SOURCE_DIR}/lib/libmupdf.a
        ${CMAKE_CURRENT_SOURCE_DIR}/lib/libmupdf-third.a
        ${CMAKE_CURRENT_SOURCE_DIR}/lib/libjxrglue.a
        ${CMAKE_CURRENT_SOURCE_DIR}/lib/libjpegxr.a
        ${CMAKE_CURRENT_SOURCE_DIR}/lib/libruntime.a
)

SET(LIBMUPDF_INC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_CURRENT_SOURCE_DIR}/include/jxrlib
)

set_source_files_properties(${CMAKE_CURRENT_SOURCE_DIR}/page_render.c ${CMAKE_CURRENT_SOURCE_DIR}/page_jxr.c ${CMAKE_CURRENT_SOURCE_DIR}/jxr_decode.c PROPERTIES COMPILE_FLAGS "-sSUPPORT_LONGJMP=wasm")
# without this, the compiler sees fmodf() written in terms of fmod() and turns
# it into a call to fmodf(): to itself, until the stack runs out
set_source_files_properties(${CMAKE_CURRENT_SOURCE_DIR}/mupdf_stubs.c PROPERTIES COMPILE_FLAGS "-fno-builtin")

add_filter(libmupdf
        "${LIBMUPDF_SRC}"
        "${LIBMUPDF_LIBS}"
        []
        ""
        "${LIBMUPDF_INC}"
        "-s SUPPORT_LONGJMP=wasm -Wl,-Bsymbolic"
        "1")
