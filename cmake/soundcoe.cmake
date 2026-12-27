function(gamecoe_fetch_soundcoe)
    if(NOT DEFINED GAMECOE_USE_SOUNDCOE)
        set(GAMECOE_USE_SOUNDCOE OFF)
    endif()

    if(GAMECOE_USE_SOUNDCOE)
        if(GAMECOE_USE_LOGCOE)
            set(SOUNDCOE_USE_LOGCOE ON)
        else()
            set(SOUNDCOE_USE_LOGCOE OFF)
        endif()
        message(STATUS "[gamecoe] Using soundcoe for sound management")
        message(STATUS "[gamecoe] To disable: \"set(GAMECOE_USE_SOUNDCOE OFF)\" before fetching gamecoe")
        set(GAMECOE_USE_SOUNDCOE 1 PARENT_SCOPE)

        if(TARGET soundcoe)
            message(STATUS "[gamecoe] soundcoe already available, skipping fetch")
            return()
        endif()

        message(STATUS "[gamecoe] Fetching soundcoe from source...")

        FetchContent_Declare(
            soundcoe
            URL https://github.com/nircoe/soundcoe/archive/refs/tags/v0.1.0.tar.gz
            URL_HASH SHA256=25f1b422ef3f009dde2de3d65e352f10a5cef45adbc60296f1d161657b3e792e
        )
        FetchContent_MakeAvailable(soundcoe)
    else()
        message(STATUS "[gamecoe] soundcoe disabled")
        message(STATUS "[gamecoe] To enable: \"set(GAMECOE_USE_SOUNDCOE ON)\" before fetching gamecoe")
        set(GAMECOE_USE_SOUNDCOE 0 PARENT_SCOPE)
    endif()

endfunction()
