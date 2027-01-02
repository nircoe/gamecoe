add_executable(gamecoe_tests
    support/scene_id.cpp
    support/test_setup.cpp
    namespace_tests.cpp
    utils/colors_tests.cpp
    utils/paths_tests.cpp
    utils/env_tests.cpp
    utils/frustum_tests.cpp
    utils/collision_tests.cpp
    utils/geometry_tests.cpp
    core/window_tests.cpp
    core/time_tests.cpp
    core/input_tests.cpp
    core/game_tests.cpp
    graphics/buffer_tests.cpp
    graphics/vertex_array_tests.cpp
    graphics/shader_tests.cpp
    graphics/texture_tests.cpp
    graphics/shape_batch_tests.cpp
    entity/entity_tests.cpp
    entity/sparse_set_tests.cpp
    entity/component_pool_tests.cpp
    entity/entities_tests.cpp
    entity/extraction_tests.cpp
    entity/command_buffer_tests.cpp
    component/transform_tests.cpp
    component/world_transform_tests.cpp
    component/parent_child_tests.cpp
    component/scene_tag_tests.cpp
    component/shape_renderer_tests.cpp
    component/shape_collider_tests.cpp
    component/camera_tests.cpp
    component/camera_matrices_tests.cpp
    system/system_tests.cpp
    system/scheduler_tests.cpp
    system/transform_system_tests.cpp
    system/camera_system_tests.cpp
    system/collision_system_tests.cpp
)

target_link_libraries(gamecoe_tests
    PRIVATE
        gamecoe
        testcoe
        glfw
)

if(WIN32)
    add_custom_command(TARGET gamecoe_tests POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                -t $<TARGET_FILE_DIR:gamecoe_tests>
                $<TARGET_RUNTIME_DLLS:gamecoe_tests>
        COMMAND_EXPAND_LISTS)
endif()

# game::create() needs soundcoe's default audio root to exist next to the test binary
if(GAMECOE_AUDIO)
    add_custom_command(TARGET gamecoe_tests POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:gamecoe_tests>/assets/audio)
endif()

target_include_directories(gamecoe_tests PRIVATE ${GAMECOE_GLAD_OUTPUT_DIR}/include)
target_include_directories(gamecoe_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

target_compile_definitions(gamecoe_tests PRIVATE GLFW_INCLUDE_NONE)

gamecoe_enable_strict_warnings(gamecoe_tests)
