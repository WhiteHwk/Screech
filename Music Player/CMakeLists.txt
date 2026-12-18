# CMakeList.txt : CMake project for Music Player, include source and define
# project specific logic here.
#
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")

# Add source to this project's executable.
add_executable (CMakeTarget "Music Player.cpp" "Music Player.h" "AudioPlayer.h" "AudioPlayer.cpp" "Track.h" "Playlist.h" "Playlist.cpp" "Library.h" "Library.cpp" "Metadata.h" "Metadata.cpp" "Gui.cpp" "Gui.h" "GuiUi.cpp" "GuiUi.h"  "Cover.h" "Cover.cpp" "Album.h" "Settings.cpp" "Settings.h" "Screech.rc" "Cache.h" "Cache.cpp")

if (MSVC)
    target_link_options(CMakeTarget PRIVATE
        $<$<NOT:$<CONFIG:Debug>>:/SUBSYSTEM:WINDOWS>
        $<$<NOT:$<CONFIG:Debug>>:/ENTRY:mainCRTStartup>)
endif()

set_target_properties(CMakeTarget PROPERTIES OUTPUT_NAME "Screech")

find_package(taglib CONFIG REQUIRED)
target_link_libraries(CMakeTarget PRIVATE TagLib::tag)

find_package(imgui CONFIG REQUIRED)
target_link_libraries(CMakeTarget PRIVATE imgui::imgui d3d11 dxgi ole32 shell32 dwmapi)

if (CMAKE_VERSION VERSION_GREATER 3.12)
  set_property(TARGET CMakeTarget PROPERTY CXX_STANDARD 20)
endif()

# TODO: Add tests and install targets if needed.
