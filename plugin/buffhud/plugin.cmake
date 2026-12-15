# Compile the reviewed MIT source subset directly. The manifest supplies the stock MPQ.
set(hud buffhud/src)
add_library(d2rl-buffhud SHARED
    ${hud}/plugin.cpp ${hud}/plugin.rc
    ${hud}/core/services.cpp ${hud}/core/hook_registry.cpp
    ${hud}/core/stat_list_post_bus.cpp ${hud}/core/stat_read_bus.cpp ${hud}/core/buff_display_bus.cpp
    ${hud}/systems/buff_tracker/buff_tracker.cpp ${hud}/systems/buff_tracker/loose_buff_hud.cpp
    ${hud}/systems/buff_hud/buff_hud.cpp ${hud}/systems/buff_hud/hud_input.cpp
    ${hud}/systems/buff_hud/icon_frame_backend.cpp ${hud}/systems/buff_hud/skill_icon_resolver.cpp
    ${hud}/systems/blood_aura/blood_aura.cpp)
function(buffhud_options target)
    core_options(${target})
    target_include_directories(${target} PRIVATE ${hud} common)
    target_link_libraries(${target} PRIVATE plugin_common mod_resources shell32 ole32)
    target_compile_features(${target} PRIVATE cxx_std_20)
    target_compile_definitions(${target} PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
endfunction()
buffhud_options(d2rl-buffhud)

if(MODKIT_BUILD_TESTS)
    enable_testing()
    add_executable(buffhud_lan buffhud/tests/lan.cpp ${hud}/systems/buff_tracker/loose_buff_hud.cpp)
    add_executable(buffhud_timer buffhud/tests/timer_metadata_test.cpp)
    foreach(check buffhud_lan buffhud_timer)
        buffhud_options(${check})
        target_compile_options(${check} PRIVATE /Gy /UNDEBUG)
        target_link_options(${check} PRIVATE /OPT:REF)
        add_test(NAME ${check} COMMAND ${check} WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
    endforeach()
endif()
