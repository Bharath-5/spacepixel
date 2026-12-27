cmake_minimum_required(VERSION 3.25)
cmake_policy(SET CMP0091 NEW)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")   # inside the program, so that it runs on a PC without Visual C++
project(spacepixel VERSION 1.0.2 LANGUAGES C CXX)
include(CTest)
option(SPACEPIXEL_SANITIZE "Build with AddressSanitizer (memory errors, leaks) and UBSan" OFF)
if(SPACEPIXEL_SANITIZE)
  add_compile_options(-g -fsanitize=address,undefined -fno-omit-frame-pointer)
  add_link_options(-fsanitize=address,undefined)
endif()
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()
include(cmake/Dependencies.cmake)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
# Shader tools run on the build machine, also when cross-compiling.
find_program(GLSLC glslc HINTS $ENV{VULKAN_SDK}/bin $ENV{VULKAN_SDK}/Bin REQUIRED)
find_program(SPIRV_AS spirv-as HINTS $ENV{VULKAN_SDK}/bin $ENV{VULKAN_SDK}/Bin REQUIRED)
find_program(SPIRV_VAL spirv-val HINTS $ENV{VULKAN_SDK}/bin $ENV{VULKAN_SDK}/Bin REQUIRED)
if(MSVC)
  add_compile_options(/utf-8 /bigobj /W3 /wd4244 /wd4267 /wd4305 /wd4838)   # float and size narrowing in literals
  add_compile_definitions(_CRT_SECURE_NO_WARNINGS NOMINMAX)
else()
  add_compile_options(-Wall -Wextra -Wno-missing-field-initializers)
endif()

set(GEN ${CMAKE_BINARY_DIR}/gen)
file(MAKE_DIRECTORY ${GEN})
file(GLOB SHADERS CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/shaders/*.glsl)
add_custom_command(OUTPUT ${GEN}/shaders_gen.cpp
  COMMAND Python3::Interpreter ${CMAKE_SOURCE_DIR}/tools/build_shaders.py ${GLSLC} ${SPIRV_AS} ${SPIRV_VAL} ${GEN} ${SHADERS}
  DEPENDS ${SHADERS} ${CMAKE_SOURCE_DIR}/tools/build_shaders.py VERBATIM)
add_custom_command(OUTPUT ${GEN}/features_gen.inc
  COMMAND Python3::Interpreter ${CMAKE_SOURCE_DIR}/tools/gen_features.py ${VK_XML} ${GEN}/features_gen.inc
  DEPENDS ${VK_XML} ${CMAKE_SOURCE_DIR}/tools/gen_features.py VERBATIM)

# API-neutral code: deliberately has no Vulkan include path or library.
add_library(core STATIC src/game/game.cpp src/harness/harness.cpp src/harness/runner.cpp src/harness/stability.cpp src/harness/stress_pool.cpp src/harness/bench.cpp src/harness/compare.cpp src/harness/html.cpp src/harness/quick.cpp src/harness/known.cpp src/harness/picture.cpp src/platform.cpp src/options.cpp src/gui/plan.cpp)
target_include_directories(core PUBLIC src)
target_compile_definitions(core PUBLIC SPACEPIXEL_VERSION="${PROJECT_VERSION}")
target_link_libraries(core PUBLIC glm::glm Threads::Threads)

# OpenCL: only headers are needed to build, the library is loaded at run time.
file(GLOB KERNELS CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/kernels/*.cl ${CMAKE_SOURCE_DIR}/kernels/*.spvasm)
add_custom_command(OUTPUT ${GEN}/kernels_gen.cpp
  COMMAND Python3::Interpreter ${CMAKE_SOURCE_DIR}/tools/embed_kernels.py ${SPIRV_AS} ${SPIRV_VAL} ${GEN}/kernels_gen.cpp ${KERNELS}
  DEPENDS ${KERNELS} ${CMAKE_SOURCE_DIR}/tools/embed_kernels.py VERBATIM)
file(GLOB CLSRC CONFIGURE_DEPENDS src/backend/opencl/*.cpp src/backend/opencl/tests/*.cpp)
add_library(opencl_backend OBJECT ${CLSRC} ${GEN}/kernels_gen.cpp)   # objects, so that self-registering suites are not dropped
target_link_libraries(opencl_backend PRIVATE core SDL3::SDL3 spacepixel_cl_headers)
if(NOT MSVC)
  target_compile_options(opencl_backend PRIVATE -O1 -Wno-misleading-indentation)
endif()

# Direct3D 11 and 12: Windows only. The shaders are compiled at run time by d3dcompiler_47.dll, a part of Windows.
if(WIN32)
  file(GLOB HLSL CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/hlsl/*.hlsl)
  add_custom_command(OUTPUT ${GEN}/hlsl_gen.cpp
    COMMAND Python3::Interpreter ${CMAKE_SOURCE_DIR}/tools/embed_hlsl.py ${GEN}/hlsl_gen.cpp ${HLSL}
    DEPENDS ${HLSL} ${CMAKE_SOURCE_DIR}/tools/embed_hlsl.py VERBATIM)
  file(GLOB DXSRC CONFIGURE_DEPENDS src/backend/d3d11/*.cpp src/backend/d3d11/tests/*.cpp)
  add_library(d3d11_backend OBJECT ${DXSRC} ${GEN}/hlsl_gen.cpp)
  target_link_libraries(d3d11_backend PRIVATE core SDL3::SDL3)
  file(GLOB DX12SRC CONFIGURE_DEPENDS src/backend/d3d12/*.cpp src/backend/d3d12/tests/*.cpp)   # uses the same shaders
  # Shader model 6 needs dxc, which comes with the Vulkan and Windows SDKs. Compiled here, so that no compiler DLL has to be shipped.
  file(GLOB HLSL6 CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/hlsl6/*.hlsl)
  find_program(DXC dxc HINTS $ENV{VULKAN_SDK}/bin $ENV{VULKAN_SDK}/Bin)
  if(NOT DXC)
    message(WARNING "dxc not found: the Direct3D 12 tests of shader model 6 will be skipped")
  endif()
  add_custom_command(OUTPUT ${GEN}/dxil_gen.cpp
    COMMAND Python3::Interpreter ${CMAKE_SOURCE_DIR}/tools/build_dxil.py $<IF:$<BOOL:${DXC}>,${DXC},-> ${GEN}/dxil_gen.cpp ${HLSL6}
    DEPENDS ${HLSL6} ${CMAKE_SOURCE_DIR}/tools/build_dxil.py ${CMAKE_SOURCE_DIR}/tools/embed_hlsl.py VERBATIM)
  add_library(d3d12_backend OBJECT ${DX12SRC} ${GEN}/dxil_gen.cpp)
  target_link_libraries(d3d12_backend PRIVATE core SDL3::SDL3)
  if(NOT MSVC)
    foreach(t d3d11_backend d3d12_backend)
      target_compile_options(${t} PRIVATE -O1 -Wno-misleading-indentation -Wno-missing-designated-field-initializers)
    endforeach()
  endif()
endif()

file(GLOB VKSRC CONFIGURE_DEPENDS src/backend/vulkan/*.cpp src/backend/vulkan/tests/*.cpp)
# Stand-alone programs for driver bug reports, see docs/KNOWN-ISSUES.md
foreach(name vk_float_controls2 vk_sliced_3d_view)
  add_executable(${name} repro/${name}.cpp)
  target_link_libraries(${name} PRIVATE Vulkan::Headers ${CMAKE_DL_LIBS})
endforeach()
if(WIN32)
  add_executable(d3d11_memory_growth repro/d3d11_memory_growth.cpp)
  target_link_libraries(d3d11_memory_growth PRIVATE d3d11 dxgi)
endif()
add_library(gui STATIC src/gui/gui.cpp src/gui/child.cpp src/gui/quick_run.cpp)
target_link_libraries(gui PRIVATE core spacepixel_imgui)
add_executable(spacepixel src/main.cpp ${VKSRC} ${GEN}/shaders_gen.cpp ${GEN}/features_gen.inc)
target_include_directories(spacepixel PRIVATE src ${GEN})
target_link_libraries(spacepixel PRIVATE core SDL3::SDL3 volk::volk ${CMAKE_DL_LIBS} opencl_backend gui)
foreach(X glm vulkan_headers volk_src)                             # with SPACEPIXEL_FETCH_DEPS, as in a release; SDL's licence asks for nothing
  foreach(N copying.txt LICENSE.md)
    if(EXISTS "${${X}_SOURCE_DIR}/${N}")
      configure_file("${${X}_SOURCE_DIR}/${N}" "${CMAKE_BINARY_DIR}/licenses/LICENSE-${X}.txt" COPYONLY)
    endif()
  endforeach()
endforeach()
add_custom_command(TARGET spacepixel POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different ${imgui_SOURCE_DIR}/LICENSE.txt $<TARGET_FILE_DIR:spacepixel>/LICENSE-imgui.txt)   # its licence must come with the program
if(WIN32)
  target_link_libraries(spacepixel PRIVATE d3d11_backend d3d12_backend d3d11 dxgi dxguid)
endif()
target_precompile_headers(spacepixel PRIVATE src/backend/vulkan/vk.h)
set_source_files_properties(${GEN}/shaders_gen.cpp src/main.cpp PROPERTIES SKIP_PRECOMPILE_HEADERS ON)
# Backend code is CPU-side setup and recording; one -O1 for all of it keeps rebuilds quick and the PCH valid.
if(NOT MSVC)
  target_compile_options(spacepixel PRIVATE -O1 -Wno-misleading-indentation)
endif()

if(BUILD_TESTING)
  add_executable(runner_test tests/runner_test.cpp)
  target_link_libraries(runner_test PRIVATE core)
  add_test(NAME runner COMMAND runner_test)
  add_executable(gui_test tests/gui_test.cpp)
  target_link_libraries(gui_test PRIVATE gui core SDL3::SDL3)
  add_test(NAME gui COMMAND gui_test)
  # Every feature on the software driver, one CTest entry per sector. Known driver faults are in src/harness/known.cpp.
  file(STRINGS src/game/sectors.h SECTOR_ROWS REGEX "SectorInfo{\"")
  string(REGEX MATCHALL "SectorInfo{\"" SECTOR_ROWS "${SECTOR_ROWS}")
  list(LENGTH SECTOR_ROWS SECTORS)
  # With the validation layers installed, any API misuse or leaked GPU object also fails the test.
  find_file(VK_LAYER VkLayer_khronos_validation.json PATHS /usr/share/vulkan/explicit_layer.d /etc/vulkan/explicit_layer.d $ENV{VULKAN_SDK}/share/vulkan/explicit_layer.d)
  if(VK_LAYER)
    set(VALIDATE --validate)
  endif()
  foreach(S RANGE 1 ${SECTORS})
    add_test(NAME lavapipe_sector${S} COMMAND spacepixel --device lavapipe --headless --tests-only --window-ticks 2 --sector ${S} --allow-known --out ${CMAKE_BINARY_DIR}/test-results ${VALIDATE})
    set_tests_properties(lavapipe_sector${S} PROPERTIES FAIL_REGULAR_EXPRESSION "VALIDATION: ;Sanitizer")
  endforeach()
  add_test(NAME lavapipe_stability COMMAND spacepixel --device lavapipe --headless --stability 0.15 --fill-memory 3 --out ${CMAKE_BINARY_DIR}/test-results ${VALIDATE})
  set_tests_properties(lavapipe_stability PROPERTIES FAIL_REGULAR_EXPRESSION "VALIDATION: ;Sanitizer")
  add_test(NAME lavapipe_quick COMMAND spacepixel --quick --api vulkan --device lavapipe --headless --allow-known --out ${CMAKE_BINARY_DIR}/test-results)
  add_test(NAME lavapipe_bench COMMAND spacepixel --device lavapipe --bench --bench-seconds 0.1 --out ${CMAKE_BINARY_DIR}/test-results)
  # The same for OpenCL, on PoCL's CPU driver. Its known faults are allowed as well.
  find_file(POCL_ICD pocl.icd PATHS /etc/OpenCL/vendors)
  if(POCL_ICD)
    add_executable(opencl_env_test tests/opencl_env_test.cpp)
    target_link_libraries(opencl_env_test PRIVATE opencl_backend core SDL3::SDL3 spacepixel_cl_headers)
    add_test(NAME opencl_env COMMAND opencl_env_test)
    add_test(NAME opencl_cpu COMMAND spacepixel --api opencl --device cpu --headless --tests-only --window-ticks 2 --allow-known --out ${CMAKE_BINARY_DIR}/test-results)
    add_test(NAME opencl_cpu_stability COMMAND spacepixel --api opencl --device cpu --headless --stability 0.15 --out ${CMAKE_BINARY_DIR}/test-results)
    add_test(NAME opencl_cpu_bench COMMAND spacepixel --api opencl --device cpu --bench --bench-seconds 0.1 --out ${CMAKE_BINARY_DIR}/test-results)
    set_tests_properties(opencl_cpu opencl_cpu_stability PROPERTIES FAIL_REGULAR_EXPRESSION "Sanitizer")
  endif()
endif()
