# PD2 Resurrected's D2RLoader plugins (ADR 0004): one project, d2rAI-toolkit's plugin_common static library plus our
# engine facts (common/pd2_engine.h) in each plugin DLL. Target: D2R 3.3 build 93847 + D2RLoader 1.4.0-beta, PluginSDK from the toolkit.
#
# Build:  powershell -ExecutionPolicy Bypass -File build.ps1   (the toolkit's plugin-template build.ps1, see there)
# Output: build/Release/core-rules.dll, core-events.dll and core-ui.dll -> tools/install.ps1 copies them to <game>/d2rloader/plugins/.
cmake_minimum_required(VERSION 3.29)
project(pd2_resurrected_plugins LANGUAGES C CXX RC)

if(MSVC AND DEFINED ENV{PD2R_MSVC_MP})
	if(NOT "$ENV{PD2R_MSVC_MP}" MATCHES "^[1-4]$")
		message(FATAL_ERROR "PD2R_MSVC_MP must be between 1 and 4")
	endif()
	# Apply before declaring targets so the plugins, native checks and SQLite all inherit the compiler limit.
	add_compile_options($<$<COMPILE_LANGUAGE:C,CXX>:/MP$ENV{PD2R_MSVC_MP}>)
endif()

function(core_options target)
	if(MSVC)
		target_compile_options(${target} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/W4 /permissive- /EHsc /utf-8>)
		set_property(TARGET ${target} PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded")  # static CRT: no VC++ runtime
	endif()
endfunction()

# Shared code: d2rAI-toolkit's plugin_common (log, off switch, crash and image guards, d2r::api, shared RVAs), plus
# our own engine facts in common/pd2_engine.h. The toolkit comes from its finder (docs/toolkit-finder.md there):
# D2R_TOOLKIT, else a walk up from here (so worktrees find it), checked against ../toolkit.version. plugin_common
# also adds the PluginSDK from the toolkit's third_party/PluginSDK.
if(D2R_TOOLKIT)  # -DD2R_TOOLKIT=<checkout> works as the environment variable does
	set(ENV{D2R_TOOLKIT} "${D2R_TOOLKIT}")
endif()
if(DEFINED ENV{D2R_TOOLKIT})
	list(APPEND CMAKE_MODULE_PATH "$ENV{D2R_TOOLKIT}/cmake")
else()
	set(_d "${CMAKE_CURRENT_SOURCE_DIR}")
	while(NOT EXISTS "${_d}/d2rAI-toolkit/cmake/FindD2rToolkit.cmake")
		get_filename_component(_p "${_d}" DIRECTORY)
		if(_p STREQUAL _d)
			message(FATAL_ERROR "d2rAI-toolkit not found beside any parent folder: set D2R_TOOLKIT")
		endif()
		set(_d "${_p}")
	endwhile()
	list(APPEND CMAKE_MODULE_PATH "${_d}/d2rAI-toolkit/cmake")
endif()
# build.ps1 passes the template's variables; this project sets each plugin's own id, version and mod in modkit_add_plugin
set(_modkit_template_vars "${MODKIT_PLUGIN_NAME}${MODKIT_MOD_NAME}${MODKIT_SOUND_ROWS}${MODKIT_TOOLKIT_DIR}")
find_package(D2rToolkit REQUIRED)  # sets D2R_TOOLKIT_DIR; a toolkit.version mismatch is a warning (fatal when D2R_TOOLKIT_STRICT=1)
add_subdirectory("${D2R_TOOLKIT_DIR}/shared/plugin-common" plugin-common)
message(STATUS "plugin_common from ${D2R_TOOLKIT_DIR}")
include(ModkitPlugin)  # modkit_add_plugin(): one plugin DLL per call, linked to plugin_common, /W4, static CRT

include(buffhud/plugin.cmake)

add_library(core_common INTERFACE)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(_grid_script "${CMAKE_CURRENT_SOURCE_DIR}/../tools/guest_item_grid.py")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_grid_script}"
    ../files/data/global/excel/armor.txt ../files/data/global/excel/weapons.txt ../files/data/global/excel/misc.txt)
execute_process(COMMAND "${Python3_EXECUTABLE}" "${_grid_script}"
    OUTPUT_VARIABLE _grid_cases COMMAND_ERROR_IS_FATAL ANY)
file(CONFIGURE OUTPUT guest_item_grid.inc CONTENT "${_grid_cases}" @ONLY)
target_include_directories(core_common INTERFACE common)
target_link_libraries(core_common INTERFACE plugin_common)

# SQLite is part of core-rules.dll. Only a build needs the pinned source archive.
include(FetchContent)
# Read the same MPQ format used in the #3124 trial. Link statically so packed installs need no extra DLL.
set(STORM_UNICODE ON)
set(STORM_SKIP_INSTALL ON)
set(STORM_USE_BUNDLED_LIBRARIES ON)
FetchContent_Declare(stormlib
    URL https://codeload.github.com/ladislav-zezula/StormLib/zip/44ebfbfc109d76e2a85bbd5d8b0c949df7e65c6f
    URL_HASH SHA256=f41099372958a149134751090047105d75020f5c0ad0003505151b4b5d6c2fac)
FetchContent_MakeAvailable(stormlib)
if(MSVC)
    set_property(TARGET storm PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded")
    file(TO_NATIVE_PATH "${stormlib_SOURCE_DIR}" _storm_root)
    target_compile_options(storm PRIVATE /Brepro "/d1trimfile:${_storm_root}")
endif()
add_library(mod_resources STATIC common/mod_resources.cpp)
target_compile_features(mod_resources PRIVATE cxx_std_20)
target_compile_definitions(mod_resources PRIVATE UNICODE _UNICODE)
target_link_libraries(mod_resources PRIVATE plugin_common StormLib::storm)
core_options(mod_resources)
target_link_libraries(core_common INTERFACE mod_resources)

# Ed25519 verification of signed player presentations (#3540) and account grants (#3602): Monocypher 4.0.2's release
# archive (audited, BSD-2/CC0).
FetchContent_Declare(monocypher
    URL https://github.com/LoupVaillant/Monocypher/releases/download/4.0.2/monocypher-4.0.2.tar.gz
    URL_HASH SHA256=38d07179738c0c90677dba3ceb7a7b8496bcfea758ba1a53e803fed30ae0879c)
FetchContent_MakeAvailable(monocypher)
add_library(monocypher STATIC "${monocypher_SOURCE_DIR}/src/monocypher.c" "${monocypher_SOURCE_DIR}/src/optional/monocypher-ed25519.c")
target_include_directories(monocypher PUBLIC "${monocypher_SOURCE_DIR}/src" "${monocypher_SOURCE_DIR}/src/optional")
# account_grant.h includes it wherever ownership is read; only core-rules verifies, so only it links the library.
target_include_directories(core_common INTERFACE "${monocypher_SOURCE_DIR}/src" "${monocypher_SOURCE_DIR}/src/optional")
if(MSVC)
    set_property(TARGET monocypher PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded")
    file(TO_NATIVE_PATH "${monocypher_SOURCE_DIR}" _mono_root)
    target_compile_options(monocypher PRIVATE /Brepro "/d1trimfile:${_mono_root}")
endif()

# Presentation trust (#3540). Release builds trust only the live keys pinned in cosmetics/presentation.h. A disposable
# test build may pin test public keys: -DPD2R_TEST_PRESENTATION_KEYS="<id>=<key>;..." (id: 1-32 of [A-Za-z0-9_-], key:
# 32 bytes, unpadded base64url). Anything else stops configuration. That DLL carries a mark plugin_repro_check refuses.
set(PD2R_TEST_PRESENTATION_KEYS "" CACHE STRING "Test-only presentation public keys; such a build never ships")
set(PD2R_PRESENTATION_TRUST "// No test presentation keys: release trust (cosmetics/presentation.h).\n")
if(PD2R_TEST_PRESENTATION_KEYS)
    set(_keys "")
    foreach(_pair IN LISTS PD2R_TEST_PRESENTATION_KEYS)
        if(NOT _pair MATCHES "^([A-Za-z0-9_-]+)=([A-Za-z0-9_-]+)$")
            message(FATAL_ERROR "PD2R_TEST_PRESENTATION_KEYS: '${_pair}' is not <id>=<key>")
        endif()
        string(LENGTH "${CMAKE_MATCH_1}" _id_size)
        string(LENGTH "${CMAKE_MATCH_2}" _key_size)
        if(_id_size GREATER 32 OR NOT _key_size EQUAL 43)
            message(FATAL_ERROR "PD2R_TEST_PRESENTATION_KEYS: '${_pair}' needs an id of 1-32 characters and a 43-character key")
        endif()
        string(APPEND _keys "{\"${CMAKE_MATCH_1}\", \"${CMAKE_MATCH_2}\"}, ")
    endforeach()
    message(WARNING "core-rules trusts TEST presentation keys: this build must not ship")
    set(PD2R_PRESENTATION_TRUST "#define PD2R_PRESENTATION_TEST_TRUST 1\n#define PD2R_PRESENTATION_TEST_KEYS ${_keys}\n")
endif()
file(CONFIGURE OUTPUT presentation_trust.h CONTENT "#pragma once\n${PD2R_PRESENTATION_TRUST}")

FetchContent_Declare(sqlite
    URL https://www.sqlite.org/2026/sqlite-amalgamation-3540100.zip
    URL_HASH SHA256=0a9c8e34352dad46006aa82836d5383bff9dc6bc9ce5a60553c05aa30e6ad1f9)
FetchContent_MakeAvailable(sqlite)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS common/player_identity.sql common/lan_progress.sql common/character_time.sql common/account_stats.sql)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/common/player_identity.sql" PLAYER_IDENTITY_SQL)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/common/lan_progress.sql" LAN_PROGRESS_SQL)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/common/character_time.sql" CHARACTER_TIME_SQL)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/common/account_stats.sql" ACCOUNT_STATS_SQL)
configure_file(common/player_identity_sql.h.in player_identity_sql.h @ONLY)
add_library(player_store STATIC common/player_store.cpp "${sqlite_SOURCE_DIR}/sqlite3.c")
target_include_directories(player_store PUBLIC common "${monocypher_SOURCE_DIR}/src" "${monocypher_SOURCE_DIR}/src/optional" PRIVATE "${sqlite_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}")
target_compile_features(player_store PUBLIC cxx_std_20)
target_compile_definitions(player_store PRIVATE SQLITE_OMIT_LOAD_EXTENSION SQLITE_DQS=0)
core_options(player_store)
if(MSVC)
    # Match the toolkit's reproducible object flags for both the C amalgamation and its C++ wrapper.
    target_compile_options(player_store PRIVATE /Brepro)
    foreach(_root "${CMAKE_CURRENT_SOURCE_DIR}" "${sqlite_SOURCE_DIR}")
        file(TO_NATIVE_PATH "${_root}" _root)
        target_compile_options(player_store PRIVATE "/d1trimfile:${_root}")
    endforeach()
endif()

# Bump with every release: Shared plugins must match between host and client.
set(CORE_RULES_VERSION "0.11.0")
modkit_add_plugin(core-rules VERSION "${CORE_RULES_VERSION}" SOURCES
	"${D2R_TOOLKIT_DIR}/plugin-template/src/skill_router.cpp"  # the toolkit's router: slot 190 dispatches this mod's skill routes
	core-events/arena_spots.cpp  # Royal Fire's ring centre reads the arena's centre spot (#962)
	core-rules/plugin.rc  # ABI manifest resource: D2RLoader rejects a plugin DLL without it
)
# The per-encounter placement data (#947), one file per encounter: built into every plugin that reads placements.h.
# Every skill/<rule>.cpp registers itself (skill/registry.h): no list to edit (#2060). Sources go straight into the DLL, so no object file is dropped.
file(GLOB CORE_RULE_SOURCES CONFIGURE_DEPENDS core-rules/skill/*.cpp)
target_sources(plugin_core_rules PRIVATE ${CORE_RULE_SOURCES})
file(GLOB CORE_PLACEMENT_SOURCES CONFIGURE_DEPENDS placements/*.cpp)
target_sources(plugin_core_rules PRIVATE ${CORE_PLACEMENT_SOURCES})
target_include_directories(plugin_core_rules PRIVATE "${D2R_TOOLKIT_DIR}/plugin-template/src")
file(GLOB PD2R_CORE_RULES_OWN CONFIGURE_DEPENDS core-rules/*.cpp core-rules/alpha/*.cpp core-rules/cosmetics/*.cpp core-rules/item/*.cpp core-rules/missile/*.cpp)
target_sources(plugin_core_rules PRIVATE ${PD2R_CORE_RULES_OWN})
target_link_libraries(plugin_core_rules PRIVATE core_common player_store monocypher bcrypt ncrypt iphlpapi ws2_32 advapi32)
target_include_directories(plugin_core_rules PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")

set(CORE_EVENTS_VERSION "0.11.0")
modkit_add_plugin(core-events VERSION "${CORE_EVENTS_VERSION}" SOURCES
	core-events/plugin.rc
)
# Feature folders (maps/, ubers/, generic/) register their parts from there (#943): new files there need no edit here.
file(GLOB CORE_EVENTS_FOLDER_SOURCES CONFIGURE_DEPENDS core-events/maps/*.cpp core-events/ubers/*.cpp core-events/generic/*.cpp)
target_sources(plugin_core_events PRIVATE ${CORE_EVENTS_FOLDER_SOURCES})
target_sources(plugin_core_events PRIVATE ${CORE_PLACEMENT_SOURCES})
target_include_directories(plugin_core_events PRIVATE core-events)
file(GLOB PD2R_CORE_EVENTS_OWN CONFIGURE_DEPENDS core-events/*.cpp)
target_sources(plugin_core_events PRIVATE ${PD2R_CORE_EVENTS_OWN})
target_link_libraries(plugin_core_events PRIVATE core_common)

# Client-only: not Shared, so its version need not match between host and client.
set(CORE_UI_VERSION "0.11.0")
modkit_add_plugin(core-ui VERSION "${CORE_UI_VERSION}" SOURCES
	core-ui/plugin.rc
)
file(GLOB PD2R_CORE_UI_OWN CONFIGURE_DEPENDS core-ui/*.cpp core-ui/binds/*.cpp core-ui/stash_affinity_parts/*.cpp core-ui/weapon_set/*.cpp core-ui/whisper/*.cpp)
target_sources(plugin_core_ui PRIVATE ${PD2R_CORE_UI_OWN})
target_link_libraries(plugin_core_ui PRIVATE core_common xinput)

# The settings host Pyre-Flies' companions look for (#2237): SDK only, client-only. Its id is the provider id they acquire.
set(SETTINGS_HOST_VERSION "0.11.0")
modkit_add_plugin(aa-settings-host VERSION "${SETTINGS_HOST_VERSION}" SOURCES
	settings-host/plugin.cpp
	settings-host/plugin.rc
)
target_link_libraries(plugin_aa_settings_host PRIVATE core_common)

# Native checks: every tests/<name>_check.cpp is a host executable (not shipped, not in `all`). A check that needs an
# extra production source names it in PD2R_CHECK_EXTRA_<name>.
set(PD2R_CHECK_EXTRA_altar_page_check core-events/altar_page.cpp)
set(PD2R_CHECK_EXTRA_invader_owner_check core-events/quantity_drops.cpp)
set(PD2R_CHECK_EXTRA_fortify_death_check core-events/maps/native_stats.cpp core-events/maps/native_area.cpp
	core-events/quantity_drops.cpp core-events/tc_roll.cpp)
set(PD2R_CHECK_EXTRA_uber_scaling_check placements/rathma.cpp placements/lucion.cpp)
set(PD2R_CHECK_EXTRA_stack_split_network_check core-rules/item/stack_split_network.cpp)
set(PD2R_CHECK_EXTRA_presentation_flow_check core-rules/cosmetics/presentation_link.cpp)
set(PD2R_CHECK_EXTRA_account_grant_check core-rules/cosmetics/device_key.cpp)
set(PD2R_CHECK_EXTRA_hosted_guests_check core-rules/cosmetics/presentation_link.cpp)
file(GLOB PD2R_CHECK_SOURCES CONFIGURE_DEPENDS tests/*_check.cpp)
foreach(_source IN LISTS PD2R_CHECK_SOURCES)
	get_filename_component(_check "${_source}" NAME_WLE)
	add_executable(${_check} EXCLUDE_FROM_ALL "${_source}" ${PD2R_CHECK_EXTRA_${_check}})
	target_include_directories(${_check} PRIVATE common core-rules core-rules/skill core-events core-ui "${D2R_TOOLKIT_DIR}/plugin-template/src" "${CMAKE_CURRENT_BINARY_DIR}")
	target_link_libraries(${_check} PRIVATE core_common)
	target_compile_features(${_check} PRIVATE cxx_std_20)
	core_options(${_check})
endforeach()
target_include_directories(plugin_core_ui PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_include_directories(guest_receipt_check PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
# The one check that needs SQLite links the store library instead of a source.
target_include_directories(player_store_check PRIVATE "${sqlite_SOURCE_DIR}")
target_link_libraries(player_store_check PRIVATE player_store)
target_link_libraries(save_file_check PRIVATE player_store)
target_link_libraries(hosted_guests_check PRIVATE monocypher bcrypt)
target_link_libraries(presentation_check PRIVATE monocypher)
target_link_libraries(account_grant_check PRIVATE monocypher bcrypt ncrypt)
target_link_libraries(presentation_flow_check PRIVATE monocypher)
target_link_libraries(played_time_check PRIVATE bcrypt)
target_link_libraries(hosted_games_check PRIVATE bcrypt)
target_link_libraries(lan_identity_check PRIVATE monocypher bcrypt iphlpapi ws2_32 advapi32)
target_compile_definitions(mod_resources_check PRIVATE UNICODE _UNICODE)
target_link_libraries(mod_resources_check PRIVATE StormLib::storm)
# Under build.ps1 -Tests, each native check source must have a matching CTest target.
if(MODKIT_BUILD_TESTS)
	enable_testing()
	file(GLOB _check_sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tests/*_check.cpp")
	if(NOT _check_sources)
		message(FATAL_ERROR "No native check sources found in plugin/tests")
	endif()
	foreach(_source IN LISTS _check_sources)
		get_filename_component(_check "${_source}" NAME_WLE)
		if(NOT TARGET "${_check}")
			message(FATAL_ERROR "Missing CMake target ${_check} for plugin/tests/${_check}.cpp")
		endif()
		set_property(TARGET "${_check}" PROPERTY EXCLUDE_FROM_ALL OFF)
		add_test(NAME "${_check}" COMMAND "${_check}")
	endforeach()
	# The shipped DLLs rebuild byte for byte (#2537): linked /Brepro, no checkout or toolkit path inside.
	add_test(NAME plugin_repro_check COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/../tools/check_plugin_repro.py"
		--root "${CMAKE_CURRENT_SOURCE_DIR}/.." --root "${D2R_TOOLKIT_DIR}"
		$<TARGET_FILE:plugin_core_rules> $<TARGET_FILE:plugin_core_events> $<TARGET_FILE:plugin_core_ui> $<TARGET_FILE:plugin_aa_settings_host> $<TARGET_FILE:d2rl-buffhud>)
	# Every signature entry an install can reach is in its plugin's entry_uses.inc, so a missing one turns it off (#1080).
	add_test(NAME entry_uses_check COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/../tools/entry_uses.py" --check
		--build "${CMAKE_CURRENT_BINARY_DIR}" --api "${D2R_TOOLKIT_DIR}/shared/plugin-common/src/d2r.h")
endif()
