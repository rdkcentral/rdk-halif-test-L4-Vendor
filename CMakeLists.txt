#[[ File: CMakeLists.txt
	Purpose: Configure shared dependencies and install data for the l4-rdk-audio-video project. ]]
cmake_minimum_required(VERSION 3.18)
project(l4-rdk-audio-video VERSION 1.0 LANGUAGES C CXX)

include(GNUInstallDirs)

set(L4_CONFIG_INSTALL_PATH "${CMAKE_INSTALL_FULL_SYSCONFDIR}/rdk/ut-core/platform.yaml" CACHE FILEPATH
	"Installed path of the default test configuration")

find_package(Threads REQUIRED)

# Prebuilt packages are staged by build-arm.sh into L4_DEPS_ROOT (usr/lib and usr/include).
# No pkg-config: each header and library is looked up only inside that folder.
if(NOT L4_DEPS_ROOT)
	message(FATAL_ERROR "L4_DEPS_ROOT is not set. Pass the staged usr folder, for example build-arm/usr.")
endif()
set(L4_INC "${L4_DEPS_ROOT}/include")
set(L4_LIB "${L4_DEPS_ROOT}/lib")

find_path(GST_INCLUDE_DIR gst/gst.h PATHS "${L4_INC}/gstreamer-1.0" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH REQUIRED)
find_path(GST_VALIDATE_INCLUDE_DIR gst/validate/validate.h PATHS "${L4_INC}/gstreamer-1.0" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH REQUIRED)
find_path(GLIB_INCLUDE_DIR glib.h PATHS "${L4_INC}/glib-2.0" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH REQUIRED)
find_path(GLIBCONFIG_INCLUDE_DIR glibconfig.h PATHS "${L4_DEPS_ROOT}/lib/glib-2.0/include" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH REQUIRED)
find_path(FFMPEG_INCLUDE_DIR libavformat/avformat.h PATHS "${L4_INC}" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH REQUIRED)
find_path(CURL_INCLUDE_DIR curl/curl.h PATHS "${L4_INC}" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH REQUIRED)
find_path(LIBFYAML_INCLUDE_DIR libfyaml.h PATHS "${L4_INC}" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH REQUIRED)

find_path(GTEST_INCLUDE_DIR gtest/gtest.h PATHS "${L4_INC}" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH REQUIRED)
find_path(GMOCK_INCLUDE_DIR gmock/gmock.h PATHS "${L4_INC}" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH REQUIRED)
find_library(GTEST_LIBRARY gtest PATHS "${L4_LIB}" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH REQUIRED)
find_library(GMOCK_LIBRARY gmock PATHS "${L4_LIB}" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH REQUIRED)

find_library(GLIB_LIBRARY glib-2.0 PATHS "${L4_LIB}" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH REQUIRED)
find_library(GOBJECT_LIBRARY gobject-2.0 PATHS "${L4_LIB}" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH REQUIRED)
find_library(GST_LIBRARY gstreamer-1.0 PATHS "${L4_LIB}" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH REQUIRED)
find_library(GST_AUDIO_LIBRARY gstaudio-1.0 PATHS "${L4_LIB}" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH REQUIRED)
find_library(GST_APP_LIBRARY gstapp-1.0 PATHS "${L4_LIB}" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH REQUIRED)
find_library(GST_VALIDATE_LIBRARY gstvalidate-1.0 PATHS "${L4_LIB}" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH REQUIRED)
find_library(AVFORMAT_LIBRARY avformat PATHS "${L4_LIB}" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH REQUIRED)
find_library(AVCODEC_LIBRARY avcodec PATHS "${L4_LIB}" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH REQUIRED)
find_library(AVUTIL_LIBRARY avutil PATHS "${L4_LIB}" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH REQUIRED)
find_library(CURL_LIBRARY curl PATHS "${L4_LIB}" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH REQUIRED)
find_library(LIBFYAML_LIBRARY fyaml PATHS "${L4_LIB}" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH REQUIRED)

# Variable names used by the target rules below.
set(GST_INCLUDE_DIRS ${GST_INCLUDE_DIR} ${GLIB_INCLUDE_DIR} ${GLIBCONFIG_INCLUDE_DIR})
set(GST_VALIDATE_INCLUDE_DIRS ${GST_VALIDATE_INCLUDE_DIR})
set(FFMPEG_INCLUDE_DIRS ${FFMPEG_INCLUDE_DIR})
set(CURL_INCLUDE_DIRS ${CURL_INCLUDE_DIR})
set(LIBFYAML_INCLUDE_DIRS ${LIBFYAML_INCLUDE_DIR})
set(LIBFYAML_LIBRARIES ${LIBFYAML_LIBRARY})
set(GST_LIBRARIES ${GST_LIBRARY} ${GST_AUDIO_LIBRARY} ${GST_APP_LIBRARY} ${GOBJECT_LIBRARY} ${GLIB_LIBRARY})
set(GST_VALIDATE_LIBRARIES ${GST_VALIDATE_LIBRARY})
set(FFMPEG_LIBRARIES ${AVFORMAT_LIBRARY} ${AVCODEC_LIBRARY} ${AVUTIL_LIBRARY})
set(CURL_LIBRARIES ${CURL_LIBRARY})
set(GST_LIBRARY_DIRS ${L4_LIB})
set(GST_VALIDATE_LIBRARY_DIRS ${L4_LIB})
set(FFMPEG_LIBRARY_DIRS ${L4_LIB})
set(CURL_LIBRARY_DIRS ${L4_LIB})
set(LIBFYAML_LIBRARY_DIRS ${L4_LIB})

# UT Core and UT Control come from the prebuilt package (libut_core.a and their headers in L4_DEPS_ROOT).
find_library(UT_CORE_LIBRARY ut_core PATHS "${L4_LIB}" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH REQUIRED)
find_path(UT_CORE_INCLUDE_DIR ut.h PATHS "${L4_INC}" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH REQUIRED)
add_library(ut_core STATIC IMPORTED)
set_target_properties(ut_core PROPERTIES
	IMPORTED_LOCATION "${UT_CORE_LIBRARY}"
	INTERFACE_INCLUDE_DIRECTORIES "${UT_CORE_INCLUDE_DIR};${CURL_INCLUDE_DIRS};${GTEST_INCLUDE_DIR};${GMOCK_INCLUDE_DIR};${LIBFYAML_INCLUDE_DIRS}"
	INTERFACE_LINK_LIBRARIES "${GMOCK_LIBRARY};${GTEST_LIBRARY};Threads::Threads;${LIBFYAML_LIBRARY}"
)

# Keep multimedia and utility dependencies centralized for child test targets.
add_library(l4-rdk-audio-video_dependencies INTERFACE)
target_include_directories(l4-rdk-audio-video_dependencies INTERFACE
	${GST_INCLUDE_DIRS}
	${GST_VALIDATE_INCLUDE_DIRS}
	${FFMPEG_INCLUDE_DIRS}
	${CURL_INCLUDE_DIRS}
)

target_link_directories(l4-rdk-audio-video_dependencies INTERFACE
	${GST_LIBRARY_DIRS}
	${GST_VALIDATE_LIBRARY_DIRS}
	${FFMPEG_LIBRARY_DIRS}
	${CURL_LIBRARY_DIRS}
)

target_link_libraries(l4-rdk-audio-video_dependencies INTERFACE
	${GST_LIBRARIES}
	${GST_VALIDATE_LIBRARIES}
	${FFMPEG_LIBRARIES}
	${CURL_LIBRARIES}
)

# The packages depend on each other inside L4_DEPS_ROOT, so the linker must search that folder for them too.
target_link_options(l4-rdk-audio-video_dependencies INTERFACE -Wl,-rpath-link,${L4_LIB})

# Select exactly one platform implementation, matching the runtime YAML selection.
set(PLATFORM_CONFIG_FILE "${CMAKE_CURRENT_SOURCE_DIR}/config/platform.yaml")
file(STRINGS "${PLATFORM_CONFIG_FILE}" PLATFORM_CONFIG_LINE
	REGEX "^[ \t]*platform[ \t]*:")
if(NOT PLATFORM_CONFIG_LINE)
	message(FATAL_ERROR "No platform: entry found in ${PLATFORM_CONFIG_FILE}")
endif()
string(REGEX REPLACE "^[ \t]*platform[ \t]*:[ \t]*" "" L4_PLATFORM_NAME
	"${PLATFORM_CONFIG_LINE}")
string(STRIP "${L4_PLATFORM_NAME}" L4_PLATFORM_NAME)
string(TOLOWER "${L4_PLATFORM_NAME}" L4_PLATFORM_NAME_LOWER)

if(L4_PLATFORM_NAME_LOWER MATCHES "amlogic")
	set(PLATFORM_VERIFICATION_SOURCE src/vts_amlogic_verification.cpp)
	set(L4_COMPILED_PLATFORM "amlogic")
elseif(L4_PLATFORM_NAME_LOWER MATCHES "broadcom")
	set(PLATFORM_VERIFICATION_SOURCE src/vts_broadcom_verification.cpp)
	set(L4_COMPILED_PLATFORM "broadcom")
elseif(L4_PLATFORM_NAME_LOWER MATCHES "realtek")
	set(PLATFORM_VERIFICATION_SOURCE src/vts_realtek_verification.cpp)
	set(L4_COMPILED_PLATFORM "realtek")
else()
	message(FATAL_ERROR "Unsupported platform '${L4_PLATFORM_NAME}' in ${PLATFORM_CONFIG_FILE}")
endif()
message(STATUS "Building L4 pipeline and verification for ${L4_COMPILED_PLATFORM}")

# The common harness and selected platform verification source make one executable.
set(AUDIO_DECODER_SOURCES
	src/vts_main.cpp
	src/vts_media_framework.cpp
	src/vts_configuration.cpp
	src/vts_audio_video.cpp
	src/vts_pipeline_management.cpp
	src/vts_verification.cpp
	src/vts_test_config.cpp
	${PLATFORM_VERIFICATION_SOURCE}
)

add_executable(l4-rdk-audio-video ${AUDIO_DECODER_SOURCES})

target_compile_features(l4-rdk-audio-video PRIVATE cxx_std_17)
target_compile_definitions(l4-rdk-audio-video PRIVATE
	L4_DEFAULT_CONFIG_PATH="${L4_CONFIG_INSTALL_PATH}"
	L4_COMPILED_PLATFORM_NAME="${L4_COMPILED_PLATFORM}"
)
if(L4_COMPILED_PLATFORM STREQUAL "amlogic")
	target_compile_definitions(l4-rdk-audio-video PRIVATE
		L4_AMLOGIC_PLATFORM
	)
elseif(L4_COMPILED_PLATFORM STREQUAL "broadcom")
	target_compile_definitions(l4-rdk-audio-video PRIVATE
		L4_BROADCOM_PLATFORM
	)
elseif(L4_COMPILED_PLATFORM STREQUAL "realtek")
	target_compile_definitions(l4-rdk-audio-video PRIVATE
		L4_REALTEK_PLATFORM
	)
endif()
target_include_directories(l4-rdk-audio-video PRIVATE
	${CMAKE_CURRENT_SOURCE_DIR}/include
)
target_link_libraries(l4-rdk-audio-video PRIVATE
	ut_core
	l4-rdk-audio-video_dependencies
)

install(TARGETS l4-rdk-audio-video
	RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}/rdkgstreamerplugin/l4test
)

install(FILES config/platform.yaml
	DESTINATION ${CMAKE_INSTALL_SYSCONFDIR}/rdk/ut-core
)

install(DIRECTORY video-inputs/
	DESTINATION ${CMAKE_INSTALL_DATADIR}/rdk/l4-rdk-audio-video/video-inputs
)
