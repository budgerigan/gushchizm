include(FetchContent)
if(POLICY CMP0135)
  cmake_policy(SET CMP0135 NEW)
endif()

# Keep upstream build options local. Ship the decoders in the executable.
function(add_codecs)
  set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
  set(CMAKE_POLICY_DEFAULT_CMP0091 NEW)
  set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)
  set(BUILD_TESTING OFF)
  set(BUILD_SHARED_LIBS OFF)
  set(BUILD_SHARED OFF)
  set(BUILD_STATIC ON)
  set(OPUS_STATIC_RUNTIME ON)
  if(APPLE)
    # A universal binary cannot assume the build host's instruction set.
    set(OPUS_DISABLE_INTRINSICS ON)
  endif()

  FetchContent_Declare(ogg
    URL https://github.com/xiph/ogg/releases/download/v1.3.6/libogg-1.3.6.tar.xz
    URL_HASH SHA256=5c8253428e181840cd20d41f3ca16557a9cc04bad4a3d04cce84808677fa1061
    SOURCE_SUBDIR skip)
  FetchContent_Declare(vorbis
    URL https://github.com/xiph/vorbis/releases/download/v1.3.7/libvorbis-1.3.7.tar.xz
    URL_HASH SHA256=b33cc4934322bcbf6efcbacf49e3ca01aadbea4114ec9589d1b1e9d20f72954b
    SOURCE_SUBDIR skip)
  FetchContent_Declare(opus
    URL https://github.com/xiph/opus/releases/download/v1.5.2/opus-1.5.2.tar.gz
    URL_HASH SHA256=65c1d2f78b9f2fb20082c38cbe47c951ad5839345876e46941612ee87f9a7ce1
    SOURCE_SUBDIR skip)
  FetchContent_Declare(opusfile
    URL https://github.com/xiph/opusfile/releases/download/v0.12/opusfile-0.12.tar.gz
    URL_HASH SHA256=118d8601c12dd6a44f52423e68ca9083cc9f2bfe72da7a8c1acb22a80ae3550b
    SOURCE_SUBDIR skip)
  FetchContent_Declare(xmp
    URL https://github.com/libxmp/libxmp/releases/download/libxmp-4.7.4/libxmp-lite-4.7.4.tar.gz
    URL_HASH SHA256=d4b6108b6e8c7ecc106403bc4bab28fb46686867a7b5247567371ad557634c12
    SOURCE_SUBDIR skip)

  FetchContent_MakeAvailable(ogg vorbis opus opusfile xmp)
  foreach(lib ogg opus xmp)
    add_subdirectory("${${lib}_SOURCE_DIR}" "${${lib}_BINARY_DIR}" EXCLUDE_FROM_ALL)
  endforeach()

  # Vorbis' upstream project requires a system Ogg. Use the same Ogg as Opus.
  set(vorbis_sources mdct smallft block envelope window lsp lpc analysis synthesis
      psy info floor1 floor0 res0 mapping0 registry codebook sharedbook lookup bitrate vorbisfile)
  list(TRANSFORM vorbis_sources PREPEND "${vorbis_SOURCE_DIR}/lib/")
  list(TRANSFORM vorbis_sources APPEND ".c")
  add_library(vorbisfile STATIC ${vorbis_sources})
  target_include_directories(vorbisfile PUBLIC "${vorbis_SOURCE_DIR}/include" PRIVATE "${vorbis_SOURCE_DIR}/lib")
  target_link_libraries(vorbisfile PUBLIC ogg)

  # Local streams only, no HTTP or TLS dependencies.
  add_library(opusfile STATIC "${opusfile_SOURCE_DIR}/src/info.c" "${opusfile_SOURCE_DIR}/src/internal.c"
      "${opusfile_SOURCE_DIR}/src/opusfile.c" "${opusfile_SOURCE_DIR}/src/stream.c")
  target_include_directories(opusfile PUBLIC "${opusfile_SOURCE_DIR}/include")
  target_link_libraries(opusfile PUBLIC ogg opus)

  foreach(lib ogg vorbis opus opusfile)
    configure_file("${${lib}_SOURCE_DIR}/COPYING" "${CMAKE_BINARY_DIR}/licenses/${lib}.txt" COPYONLY)
  endforeach()
  configure_file("${xmp_SOURCE_DIR}/README" "${CMAKE_BINARY_DIR}/licenses/libxmp-lite.txt" COPYONLY)
endfunction()

add_codecs()
