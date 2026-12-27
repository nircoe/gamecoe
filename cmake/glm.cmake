function(gamecoe_fetch_glm)
    if(TARGET glm::glm-header-only)
        message(STATUS "[gamecoe] glm already available, skipping fetch")
        return()
    endif()

    message(STATUS "[gamecoe] Fetching glm from source...")

    set(CMAKE_WARN_DEPRECATED OFF CACHE BOOL "" FORCE)
    set(GLM_QUIET ON CACHE BOOL "" FORCE)
    set(CMAKE_POLICY_VERSION_MINIMUM 3.10 CACHE STRING "" FORCE)

    FetchContent_Declare(
        glm
        URL https://github.com/g-truc/glm/archive/refs/tags/1.0.1.tar.gz
        URL_HASH SHA256=9f3174561fd26904b23f0db5e560971cbf9b3cbda0b280f04d5c379d03bf234c
    )
    FetchContent_MakeAvailable(glm)

    set(CMAKE_WARN_DEPRECATED ON CACHE BOOL "" FORCE)
    unset(CMAKE_POLICY_VERSION_MINIMUM CACHE)
endfunction()
