# Image-Line's FL Studio SDK, for the native FL Studio plugins.
#
# The SDK belongs to Image-Line and has no open-source licence, so none of its files are in this
# repository (D19). They are fetched here at build time, pinned by hash, from the public "fpsdk" crate,
# into a folder that git ignores. To use the official download instead, put its fp_*.h and fp_*.cpp
# files in third_party/flsdk yourself.
#
# Gives the target tkt_flsdk.
set(tkt_flsdk_dir "${CMAKE_CURRENT_LIST_DIR}/../third_party/flsdk")
get_filename_component(tkt_flsdk_dir "${tkt_flsdk_dir}" ABSOLUTE)

if(NOT EXISTS "${tkt_flsdk_dir}/fp_plugclass.h")
    set(tkt_flsdk_archive "${CMAKE_BINARY_DIR}/flsdk/fpsdk-1.0.3.tar.gz")
    foreach(try 1 2 3) # a download can break off
        file(DOWNLOAD https://static.crates.io/crates/fpsdk/fpsdk-1.0.3.crate "${tkt_flsdk_archive}"
            STATUS tkt_flsdk_status TLS_VERIFY ON)
        list(GET tkt_flsdk_status 0 tkt_flsdk_failed)
        if(NOT tkt_flsdk_failed)
            break()
        endif()
    endforeach()
    if(tkt_flsdk_failed)
        message(FATAL_ERROR "The FL Studio SDK could not be fetched (${tkt_flsdk_status}). Build without the native FL Studio plugins: -DTKT_BUILD_FL=OFF")
    endif()
    file(SHA256 "${tkt_flsdk_archive}" tkt_flsdk_hash)
    if(NOT tkt_flsdk_hash STREQUAL "bddd75860dd531e0b277f1b6aa8bb0df702d45a3005f7ded675964e24804d4ee")
        file(REMOVE "${tkt_flsdk_archive}")
        message(FATAL_ERROR "The FL Studio SDK download is not the pinned one: ${tkt_flsdk_hash}")
    endif()
    file(ARCHIVE_EXTRACT INPUT "${tkt_flsdk_archive}" DESTINATION "${CMAKE_BINARY_DIR}/flsdk")
    file(GLOB tkt_flsdk_files "${CMAKE_BINARY_DIR}/flsdk/fpsdk-1.0.3/src/cxx/fp_*")
    file(COPY ${tkt_flsdk_files} DESTINATION "${tkt_flsdk_dir}")
endif()

add_library(tkt_flsdk STATIC "${tkt_flsdk_dir}/fp_plugclass.cpp")
target_include_directories(tkt_flsdk SYSTEM PUBLIC "${tkt_flsdk_dir}")
if(WIN32)
    # The SDK's header needs these before it and does not include them itself.
    target_compile_definitions(tkt_flsdk PUBLIC NOMINMAX)
    if(MSVC)
        target_compile_options(tkt_flsdk PRIVATE /FIwindows.h /FImmsystem.h /FImmreg.h /w)
    else()
        target_compile_options(tkt_flsdk PRIVATE "SHELL:-include windows.h" "SHELL:-include mmsystem.h" "SHELL:-include mmreg.h" -w)
    endif()
else()
    target_compile_options(tkt_flsdk PRIVATE -w)
endif()
