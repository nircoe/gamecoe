function(gamecoe_fetch_logcoe)
    if(NOT DEFINED GAMECOE_USE_LOGCOE)
        set(GAMECOE_USE_LOGCOE OFF)
    endif()

    if(GAMECOE_USE_LOGCOE)
        message(STATUS "[gamecoe] Using logcoe for logging")
        message(STATUS "[gamecoe] To disable: \"set(GAMECOE_USE_LOGCOE OFF)\" before fetching gamecoe")
        set(GAMECOE_USE_LOGCOE 1 PARENT_SCOPE)

        if(TARGET logcoe)
            message(STATUS "[gamecoe] logcoe already available, skipping fetch")
            return()
        endif()

        message(STATUS "[gamecoe] Fetching logcoe from source...")

        FetchContent_Declare(
            logcoe
            URL https://github.com/nircoe/logcoe/archive/refs/tags/v0.1.1.tar.gz
            URL_HASH SHA256=03401971fa4f0dc23a2d4f780eaa89844da62206e5d0e27f6c89ceb31208e200
        )
        FetchContent_MakeAvailable(logcoe)
    else()
        message(STATUS "[gamecoe] logcoe disabled")
        message(STATUS "[gamecoe] To enable: \"set(GAMECOE_USE_LOGCOE ON)\" before fetching gamecoe")
        set(GAMECOE_USE_LOGCOE 0 PARENT_SCOPE)
    endif()

endfunction()
