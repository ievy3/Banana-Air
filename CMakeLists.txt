cmake_minimum_required(VERSION 3.16)
# 버전은 VERSION 파일 하나에만 적는다. 크레딧 화면과 설치 ZIP의 이름이 이것을 따른다
file(STRINGS VERSION BA_VERSION LIMIT_COUNT 1)
project(BananaAir VERSION ${BA_VERSION} LANGUAGES CXX)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS VERSION)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
	set(CMAKE_BUILD_TYPE Release)
endif()
add_compile_options(-Wall -Wextra)

# 의존성은 scripts/build-deps.sh가 .deps/<아키텍처>에 만든다
if(NOT BA_DEPS)
	set(BA_DEPS ${CMAKE_SOURCE_DIR}/.deps/${CMAKE_SYSTEM_PROCESSOR})
endif()
find_package(Threads REQUIRED)
find_program(PYTHON3 python3 REQUIRED)

add_library(core STATIC src/core/app.cpp src/core/bluetooth.cpp src/core/countries.cpp src/core/http.cpp src/core/json.cpp src/core/lists.cpp src/core/m3u.cpp src/core/phone.cpp src/core/playback.cpp src/core/receiver.cpp src/core/search.cpp src/core/state.cpp src/core/stream.cpp src/core/strings.cpp src/core/update.cpp)
target_include_directories(core PUBLIC src)

enable_testing()
add_executable(core-test tests/core_test.cpp)
target_link_libraries(core-test core)
target_compile_options(core-test PRIVATE -O0)	# 시험 코드만. 최적화하면 컴파일이 몇 배 오래 걸린다. core는 그대로다
add_test(NAME core COMMAND core-test)

if(EXISTS ${BA_DEPS}/lib)
	set(THEMES src/ui/accent.cpp src/ui/theme.cpp src/ui/theme_dial.cpp src/ui/theme_night.cpp src/ui/theme_wave.cpp src/ui/theme_black.cpp src/ui/theme_white.cpp)
	add_executable(banana-air src/main.cpp src/platform/phone_server.cpp src/platform/platform.cpp src/player/airplay.cpp src/player/bluetooth.cpp src/player/fetcher.cpp src/player/ffplayer.cpp src/player/mdns.cpp src/player/mockplayer.cpp src/player/net.cpp src/player/outputs.cpp src/player/speaker.cpp src/player/updater.cpp src/third_party/qrcodegen.cpp src/ui/canvas.cpp
		${THEMES} src/ui/views.cpp src/ui/visualizer.cpp)
	set_source_files_properties(src/ui/views.cpp src/player/net.cpp src/player/updater.cpp PROPERTIES COMPILE_DEFINITIONS BA_VERSION="${BA_VERSION}")
	target_include_directories(banana-air PRIVATE ${BA_DEPS}/include ${BA_DEPS}/include/SDL2 /usr/include/freetype2)
	# 이름 뒤 숫자는 ABI 버전이다. SDL2와 FreeType은 BananaOS의 것을, FFmpeg은 함께 넣은 것을 쓴다
	if(NOT BA_SDL)
		set(BA_SDL ${BA_DEPS}/lib/libSDL2-2.0.so.0)
	endif()
	if(NOT BA_FREETYPE)
		find_library(BA_FREETYPE NAMES freetype libfreetype.so.6 REQUIRED)
	endif()
	# An isolated projectM installation can supplement an existing set of FFmpeg and SDL dependencies.
	set(PM_PREFIX "${BA_DEPS}")
	if(NOT EXISTS "${PM_PREFIX}/lib/libprojectM-4.so.4")
		set(PM_PREFIX "$ENV{HOME}/.cache/banana-air/projectM-4.1.8/${CMAKE_SYSTEM_PROCESSOR}")
		if(NOT EXISTS "${PM_PREFIX}/lib/libprojectM-4.so.4")
			message(FATAL_ERROR "Missing projectM 4.1.8. Run scripts/build-deps.sh ${CMAKE_SYSTEM_PROCESSOR}")
		endif()
		target_include_directories(banana-air PRIVATE "${PM_PREFIX}/include")
		target_link_directories(banana-air PRIVATE "${PM_PREFIX}/lib")
	endif()
	target_link_libraries(banana-air core ${BA_DEPS}/lib/libavformat.so.61 ${BA_DEPS}/lib/libavcodec.so.61 ${BA_DEPS}/lib/libswscale.so.8
		${BA_DEPS}/lib/libswresample.so.5 ${BA_DEPS}/lib/libavutil.so.59 ${PM_PREFIX}/lib/libprojectM-4.so.4 EGL GLESv2 ${BA_SDL} ${BA_FREETYPE} Threads::Threads)
	target_link_options(banana-air PRIVATE -static-libstdc++ -static-libgcc -Wl,--allow-shlib-undefined)
	set_target_properties(banana-air PROPERTIES BUILD_RPATH "${BA_DEPS}/lib" RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

	# 문구가 화면의 제자리에 들어가는지 실제 글꼴로 재고, 테마마다 글자와 바탕의 명암비를 본다
	add_executable(text-test tests/text_test.cpp src/ui/canvas.cpp ${THEMES})
	target_include_directories(text-test PRIVATE ${BA_DEPS}/include ${BA_DEPS}/include/SDL2 /usr/include/freetype2)
	target_link_libraries(text-test core ${BA_SDL} ${BA_FREETYPE})
	target_link_options(text-test PRIVATE -static-libstdc++ -static-libgcc -Wl,--allow-shlib-undefined)
	set_target_properties(text-test PROPERTIES BUILD_RPATH "${BA_DEPS}/lib")
	add_test(NAME text COMMAND text-test ${CMAKE_SOURCE_DIR}/assets/fonts)

	set(IMG)
	set(ART)
	file(GLOB PRESETS CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/assets/presets/*)
	file(GENERATE OUTPUT ${CMAKE_BINARY_DIR}/presets.txt CONTENT "${PRESETS}")	# rewritten only when the list changes, so a removed preset is noticed too
	file(GLOB_RECURSE FONTS ${CMAKE_SOURCE_DIR}/assets/fonts/*)
	foreach(n 16 32 64 128 256)
		list(APPEND IMG icon${n}=${CMAKE_SOURCE_DIR}/assets/icons/graphite-${n}.png)
	endforeach()
	list(APPEND IMG modern=${CMAKE_SOURCE_DIR}/assets/modern.png)
	list(APPEND ART ${CMAKE_SOURCE_DIR}/assets/modern.png)
	foreach(n night dial wave black white)
		list(APPEND IMG radio-${n}=${CMAKE_SOURCE_DIR}/assets/radio/${n}.png)
		list(APPEND ART ${CMAKE_SOURCE_DIR}/assets/radio/${n}.png)
	endforeach()
	add_custom_command(OUTPUT ${CMAKE_BINARY_DIR}/share/.stamp
		# 이름이 바뀐 옛 그림이 설치 ZIP에 섞이지 않게 비우고 다시 만든다
		COMMAND ${CMAKE_COMMAND} -E rm -rf ${CMAKE_BINARY_DIR}/share/images
		COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_BINARY_DIR}/share/images
		COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/assets/fonts ${CMAKE_BINARY_DIR}/share/fonts
		COMMAND ${CMAKE_COMMAND} -E rm -rf ${CMAKE_BINARY_DIR}/share/presets
		COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/assets/presets ${CMAKE_BINARY_DIR}/share/presets
		COMMAND ${PYTHON3} ${CMAKE_SOURCE_DIR}/tools/pack_assets.py ${CMAKE_BINARY_DIR}/share/images ${IMG}
		COMMAND ${CMAKE_COMMAND} -E touch ${CMAKE_BINARY_DIR}/share/.stamp
		DEPENDS tools/pack_assets.py ${ART} ${FONTS} ${PRESETS} ${CMAKE_BINARY_DIR}/presets.txt VERBATIM)
	add_custom_target(assets ALL DEPENDS ${CMAKE_BINARY_DIR}/share/.stamp)
	add_dependencies(banana-air assets)
else()
	message(STATUS "${BA_DEPS}가 없어 핵심 로직과 시험만 빌드합니다")
endif()
