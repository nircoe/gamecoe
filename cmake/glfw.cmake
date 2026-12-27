function(gamecoe_fetch_glfw)
    if(TARGET glfw)
        message(STATUS "[gamecoe] glfw already available, skipping fetch")
        return()
    endif()

    message(STATUS "[gamecoe] Fetching GLFW from source...")

    set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
    set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)

    if(UNIX AND NOT APPLE)
        option(GAMECOE_GLFW_WAYLAND "Enable Wayland support" ON)
        option(GAMECOE_GLFW_X11 "Enable X11 support" ON)

        message(STATUS "[gamecoe] GLFW window system (Linux):")
        if(GAMECOE_GLFW_WAYLAND)
            message(STATUS "[gamecoe] Wayland: ENABLED")
        else()
            message(STATUS "[gamecoe] Wayland: DISABLED")
        endif()
        if(GAMECOE_GLFW_X11)
            message(STATUS "[gamecoe] X11: ENABLED")
        else()
            message(STATUS "[gamecoe] X11: DISABLED")
        endif()
        message(STATUS "[gamecoe] To change: \"set(GAMECOE_GLFW_WAYLAND OFF)\" or \"set(GAMECOE_GLFW_X11 OFF)\" before fetching gamecoe")

        if(NOT GAMECOE_GLFW_WAYLAND AND NOT GAMECOE_GLFW_X11)
            message(FATAL_ERROR "[gamecoe] Linux requires at least X11 or Wayland")
        endif()
        set(GLFW_BUILD_WAYLAND ${GAMECOE_GLFW_WAYLAND} CACHE BOOL "" FORCE)
        set(GLFW_BUILD_X11 ${GAMECOE_GLFW_X11} CACHE BOOL "" FORCE)

        option(GAMECOE_QUIET_GRAPHICS_WARNINGS "Suppress system graphics warnings (libdecor, Mesa)" ON)
        if(GAMECOE_QUIET_GRAPHICS_WARNINGS)
            message(STATUS "[gamecoe] Graphics warnings suppressed")
            message(STATUS "[gamecoe] To show warnings: \"set(GAMECOE_QUIET_GRAPHICS_WARNINGS OFF)\" before fetching gamecoe")
            set(GAMECOE_QUIET_GRAPHICS_WARNINGS 1)
        else()
            message(STATUS "[gamecoe] Showing all graphics warnings")
            message(STATUS "[gamecoe] To suppress: \"set(GAMECOE_QUIET_GRAPHICS_WARNINGS ON)\" before fetching gamecoe")
            set(GAMECOE_QUIET_GRAPHICS_WARNINGS 0)
        endif()
    endif()

    FetchContent_Declare(
        GLFW
        URL https://github.com/glfw/glfw/archive/refs/tags/3.4.tar.gz
        URL_HASH SHA256=c038d34200234d071fae9345bc455e4a8f2f544ab60150765d7704e08f3dac01
    )
    FetchContent_MakeAvailable(glfw)
endfunction()
