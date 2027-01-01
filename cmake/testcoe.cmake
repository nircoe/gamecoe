function(gamecoe_fetch_testcoe)
    if(TARGET testcoe)
        message(STATUS "[gamecoe] testcoe already available, skipping fetch")
        return()
    endif()

    message(STATUS "[gamecoe] Fetching testcoe from source...")
    message(STATUS "[gamecoe] To change: \"set(GAMECOE_BUILD_TESTS OFF)\" before fetching gamecoe")

    FetchContent_Declare(
        testcoe
        URL https://github.com/nircoe/testcoe/archive/refs/tags/v0.4.0.tar.gz
        URL_HASH SHA256=5b83afe5f8577ad43aeb1c9fd28a837a7ac2c915de5fe5e6e3fe08866b77c816
    )
    FetchContent_MakeAvailable(testcoe)
endfunction()
