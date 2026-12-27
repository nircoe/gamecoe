function(gamecoe_fetch_testcoe)
    if(TARGET testcoe)
        message(STATUS "[gamecoe] testcoe already available, skipping fetch")
        return()
    endif()

    message(STATUS "[gamecoe] Fetching testcoe from source...")
    message(STATUS "[gamecoe] To change: \"set(GAMECOE_BUILD_TESTS OFF)\" before fetching gamecoe")

    FetchContent_Declare(
        testcoe
        URL https://github.com/nircoe/testcoe/archive/refs/tags/v0.2.0.tar.gz
        URL_HASH SHA256=fe961e3e6cf68e9792682ac4c0264bd7721849c7634ee75fd4b65e28dd00749a
    )
    FetchContent_MakeAvailable(testcoe)
endfunction()
