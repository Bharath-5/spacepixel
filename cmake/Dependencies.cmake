# Uses installed libraries when they are new enough and downloads the rest, so a plain checkout builds anywhere.
include(FetchContent)
set(FETCHCONTENT_QUIET ON)
set(CMAKE_THREAD_PREFER_PTHREAD TRUE)
find_package(Threads REQUIRED)
option(SPACEPIXEL_FETCH_DEPS "Always download SDL3, glm, volk and the Vulkan headers" OFF)
set(VULKAN_VERSION 1.4.370)   # headers, volk and vk.xml must match each other

if(NOT SPACEPIXEL_FETCH_DEPS)
  find_package(SDL3 3.2 CONFIG QUIET)
  find_package(glm CONFIG QUIET)
  find_package(VulkanHeaders ${VULKAN_VERSION} CONFIG QUIET)
  find_package(volk ${VULKAN_VERSION} CONFIG QUIET)
endif()

if(NOT SDL3_FOUND)
  message(STATUS "Downloading SDL3")
  set(SDL_SHARED OFF CACHE BOOL "" FORCE)
  set(SDL_STATIC ON CACHE BOOL "" FORCE)
  set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
  foreach(X AUDIO CAMERA GPU JOYSTICK HAPTIC HIDAPI SENSOR DIALOG TRAY)   # not used
    set(SDL_${X} OFF CACHE BOOL "" FORCE)
  endforeach()
  set(SDL_RENDER ON CACHE BOOL "" FORCE)
  foreach(X D3D D3D11 D3D12 VULKAN)   # the GUI draws on the CPU, so that it does not depend on the driver being tested
    set(SDL_RENDER_${X} OFF CACHE BOOL "" FORCE)
  endforeach()
  FetchContent_Declare(SDL3 URL https://github.com/libsdl-org/SDL/releases/download/release-3.4.22/SDL3-3.4.22.tar.gz DOWNLOAD_EXTRACT_TIMESTAMP ON EXCLUDE_FROM_ALL)
  FetchContent_MakeAvailable(SDL3)
endif()
if(NOT TARGET glm::glm)
  message(STATUS "Downloading glm")
  FetchContent_Declare(glm URL https://github.com/g-truc/glm/archive/refs/tags/1.0.3.tar.gz DOWNLOAD_EXTRACT_TIMESTAMP ON EXCLUDE_FROM_ALL)
  FetchContent_MakeAvailable(glm)
endif()
if(VulkanHeaders_FOUND AND volk_FOUND)
  get_target_property(VK_INCLUDE Vulkan::Headers INTERFACE_INCLUDE_DIRECTORIES)
  find_file(VK_XML vk.xml PATHS ${VK_INCLUDE}/../share/vulkan/registry /usr/share/vulkan/registry $ENV{VULKAN_SDK}/share/vulkan/registry NO_CMAKE_FIND_ROOT_PATH REQUIRED)
else()
  message(STATUS "Downloading Vulkan headers and volk")
  FetchContent_Declare(vulkan_headers URL https://github.com/KhronosGroup/Vulkan-Headers/archive/refs/tags/vulkan-sdk-${VULKAN_VERSION}.0.tar.gz DOWNLOAD_EXTRACT_TIMESTAMP ON EXCLUDE_FROM_ALL)
  FetchContent_Declare(volk_src URL https://github.com/zeux/volk/archive/refs/tags/vulkan-sdk-${VULKAN_VERSION}.0.tar.gz DOWNLOAD_EXTRACT_TIMESTAMP ON SOURCE_SUBDIR none)
  FetchContent_MakeAvailable(vulkan_headers volk_src)
  add_library(spacepixel_volk STATIC ${volk_src_SOURCE_DIR}/volk.c)
  target_include_directories(spacepixel_volk PUBLIC ${volk_src_SOURCE_DIR})
  target_link_libraries(spacepixel_volk PUBLIC Vulkan::Headers)
  add_library(volk::volk ALIAS spacepixel_volk)
  set(VK_XML ${vulkan_headers_SOURCE_DIR}/registry/vk.xml)
endif()

set(OPENCL_HEADERS_TAG v2026.05.29)
add_library(spacepixel_cl_headers INTERFACE)
if(NOT SPACEPIXEL_FETCH_DEPS)
  find_package(OpenCLHeaders CONFIG QUIET)
endif()
unset(OPENCL_HEADERS_RECENT CACHE)
if(TARGET OpenCL::Headers)   # the package has no useful version number, so try the newest names the tests use
  include(CheckCXXSourceCompiles)
  set(CMAKE_REQUIRED_LIBRARIES OpenCL::Headers)
  set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
  check_cxx_source_compiles("
    #define CL_TARGET_OPENCL_VERSION 300
    #define CL_ENABLE_BETA_EXTENSIONS
    #include <CL/cl.h>
    #include <CL/cl_function_types.h>
    #include <CL/cl_ext.h>
    clSetKernelArgDevicePointerEXT_fn a; clCommandNDRangeKernelKHR_fn b; clGetKernelSuggestedLocalWorkSizeKHR_fn c; clCreateSemaphoreWithPropertiesKHR_fn d; clHostMemAllocINTEL_fn e; clCreateBufferWithProperties_fn f;
    cl_mem_device_address_ext g = CL_MEM_DEVICE_ADDRESS_EXT + CL_MEM_DEVICE_PRIVATE_ADDRESS_EXT + CL_DEVICE_UUID_KHR + CL_QUEUE_PRIORITY_KHR + CL_DEVICE_SUB_GROUP_SIZES_INTEL;
    int call(cl_command_buffer_khr x, cl_kernel k, size_t n, cl_sync_point_khr s) { return b(x, nullptr, nullptr, k, 1, nullptr, &n, nullptr, 1, &s, nullptr, nullptr); }" OPENCL_HEADERS_RECENT)
  unset(CMAKE_REQUIRED_LIBRARIES)
  unset(CMAKE_TRY_COMPILE_TARGET_TYPE)
endif()
if(OPENCL_HEADERS_RECENT)
  target_link_libraries(spacepixel_cl_headers INTERFACE OpenCL::Headers)
else()
  message(STATUS "Downloading OpenCL headers")
  FetchContent_Declare(opencl_headers URL https://github.com/KhronosGroup/OpenCL-Headers/archive/refs/tags/${OPENCL_HEADERS_TAG}.tar.gz DOWNLOAD_EXTRACT_TIMESTAMP ON EXCLUDE_FROM_ALL SOURCE_SUBDIR none)
  FetchContent_MakeAvailable(opencl_headers)
  target_include_directories(spacepixel_cl_headers INTERFACE ${opencl_headers_SOURCE_DIR})
endif()

# The GUI. Always downloaded, because packages of it differ in which files they contain.
FetchContent_Declare(imgui URL https://github.com/ocornut/imgui/archive/refs/tags/v1.93.1.tar.gz URL_HASH SHA256=ab054563b427b32d3096a1bd975813d355aaabecfeb537f13cfda9d1dedfe2af DOWNLOAD_EXTRACT_TIMESTAMP ON EXCLUDE_FROM_ALL SOURCE_SUBDIR none)
FetchContent_MakeAvailable(imgui)
add_library(spacepixel_imgui STATIC ${imgui_SOURCE_DIR}/imgui.cpp ${imgui_SOURCE_DIR}/imgui_draw.cpp ${imgui_SOURCE_DIR}/imgui_tables.cpp ${imgui_SOURCE_DIR}/imgui_widgets.cpp
  ${imgui_SOURCE_DIR}/misc/cpp/imgui_stdlib.cpp ${imgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp ${imgui_SOURCE_DIR}/backends/imgui_impl_sdlrenderer3.cpp)
target_include_directories(spacepixel_imgui SYSTEM PUBLIC ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends ${imgui_SOURCE_DIR}/misc/cpp)
target_link_libraries(spacepixel_imgui PUBLIC SDL3::SDL3)
