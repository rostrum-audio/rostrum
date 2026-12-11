find_package(Qt6 REQUIRED COMPONENTS Test)

function(rostrum_add_test name)
    add_executable(${name} ${name}.cpp)
    target_link_libraries(${name} PRIVATE rostrum_engine Qt6::Test)
    target_compile_definitions(${name} PRIVATE ROSTRUM_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data")
    add_test(NAME ${name} COMMAND ${name})
    set_tests_properties(${name} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endfunction()

rostrum_add_test(tst_opendeck)
rostrum_embed_opendeck(tst_opendeck)

rostrum_add_test(tst_paths)
rostrum_add_test(tst_requirements)
rostrum_add_test(tst_model)
rostrum_add_test(tst_appidentity)
rostrum_add_test(tst_appclassifier)
rostrum_add_test(tst_javaapps)
rostrum_add_test(tst_privacy)
rostrum_add_test(tst_scenes)
rostrum_add_test(tst_controls)
rostrum_add_test(tst_signalthrottle)
rostrum_add_test(tst_quitsignals)
target_sources(tst_quitsignals PRIVATE ../src/app/QuitSignals.cpp)
target_include_directories(tst_quitsignals PRIVATE ${PROJECT_SOURCE_DIR}/src)
set_tests_properties(tst_quitsignals PROPERTIES TIMEOUT 60)
rostrum_add_test(tst_cli)
target_sources(tst_cli PRIVATE
    ../src/app/AppController.cpp
    ../src/app/Cli.cpp
    ../src/app/DBusControl.cpp
)
target_include_directories(tst_cli PRIVATE ${PROJECT_SOURCE_DIR}/src)
find_package(Qt6 REQUIRED COMPONENTS DBus Gui Qml)
find_package(KF6I18n 6.8 REQUIRED)
target_link_libraries(tst_cli PRIVATE Qt6::DBus Qt6::Gui Qt6::Qml KF6::I18n)
set_tests_properties(tst_cli PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;PIPEWIRE_REMOTE=rostrum-test-none")
rostrum_add_test(tst_engine)
rostrum_add_test(tst_history)
rostrum_add_test(tst_backup)
rostrum_add_test(tst_ruleexport)
rostrum_add_test(tst_autostart)
rostrum_add_test(tst_testtone)
rostrum_add_test(tst_micfilters)
rostrum_add_test(tst_obs)
target_link_libraries(tst_obs PRIVATE rostrum_obs)
find_package(KF6I18n 6.8 REQUIRED)
find_package(Qt6 REQUIRED COMPONENTS Gui Qml)
rostrum_add_test(tst_recordingtracks)
target_sources(tst_recordingtracks PRIVATE
    ../src/app/AppController.cpp
    ../src/app/Obs.cpp
    ../src/app/ObsRecording.cpp
)
target_include_directories(tst_recordingtracks PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(tst_recordingtracks PRIVATE rostrum_obs Qt6::Gui Qt6::Qml KF6::I18n)
rostrum_add_test(tst_updater)
target_sources(tst_updater PRIVATE
    ../src/app/AppController.cpp
    ../src/app/Updater.cpp
)
target_include_directories(tst_updater PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_compile_definitions(tst_updater PRIVATE ROSTRUM_UPDATE_URL="https://localhost/unused.json")
find_package(Qt6 REQUIRED COMPONENTS Network)
target_link_libraries(tst_updater PRIVATE rostrum_obs Qt6::Gui Qt6::Qml Qt6::Network KF6::I18n)
rostrum_add_test(tst_opendecksetup)
rostrum_embed_opendeck(tst_opendecksetup)
target_sources(tst_opendecksetup PRIVATE
    ../src/app/AppController.cpp
    ../src/app/OpenDeckSetup.cpp
)
target_include_directories(tst_opendecksetup PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(tst_opendecksetup PRIVATE rostrum_obs Qt6::Gui Qt6::Qml KF6::I18n)
set_tests_properties(tst_opendecksetup PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;PIPEWIRE_REMOTE=rostrum-test-none")
rostrum_add_test(tst_capturewatch)
target_link_libraries(tst_capturewatch PRIVATE rostrum_obs)
rostrum_add_test(tst_readiness)
target_link_libraries(tst_readiness PRIVATE rostrum_obs)

if(TARGET rostrum-dsp)
    add_executable(tst_dsp tst_dsp.cpp)
    target_link_libraries(tst_dsp PRIVATE Qt6::Test ${CMAKE_DL_LIBS})
    target_include_directories(tst_dsp PRIVATE ${PROJECT_SOURCE_DIR}/src)
    target_compile_definitions(tst_dsp PRIVATE ROSTRUM_DSP_PLUGIN="$<TARGET_FILE:rostrum-dsp>")
    if(ROSTRUM_DSP_DENOISE)
        target_compile_definitions(tst_dsp PRIVATE ROSTRUM_DSP_DENOISE)
    endif()
    add_dependencies(tst_dsp rostrum-dsp)
    add_test(NAME tst_dsp COMMAND tst_dsp)
endif()

find_package(Qt6 QUIET COMPONENTS QuickTest)
if(TARGET rostrum AND TARGET Qt6::QuickTest)
    find_package(KF6I18n 6.8 REQUIRED)
    find_package(Qt6 REQUIRED COMPONENTS Qml)
    add_executable(tst_quick tst_quick.cpp ../src/app/RowsModel.cpp)
    target_include_directories(tst_quick PRIVATE ${PROJECT_SOURCE_DIR}/src)
    target_link_libraries(tst_quick PRIVATE Qt6::QuickTest Qt6::Qml KF6::I18n KF6::I18nQml)
    target_compile_definitions(tst_quick PRIVATE ROSTRUM_QML_STUBS="${CMAKE_CURRENT_SOURCE_DIR}/qml/stubs")
    add_test(NAME tst_quick COMMAND tst_quick -input ${CMAKE_CURRENT_SOURCE_DIR}/qml)
    set_tests_properties(tst_quick PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()

find_program(DBUS_RUN_SESSION dbus-run-session)
find_program(GDBUS gdbus)
if(TARGET rostrum AND DBUS_RUN_SESSION AND GDBUS)
    add_test(NAME dbus_control COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/dbus-control.sh $<TARGET_FILE:rostrum>)
    set_tests_properties(dbus_control PROPERTIES TIMEOUT 120)
endif()
find_program(DBUS_DAEMON dbus-daemon)
if(TARGET rostrum AND DBUS_DAEMON AND GDBUS)
    # A lost session bus: Rostrum must still quit on SIGTERM, and must not crash. The startup case
    # skips itself (77) on Qt before 6.11.3, which aborts there (QTBUG-149316).
    foreach(case running startup)
        add_test(NAME session_bus_lost_${case} COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/session-bus-lost.sh
            $<TARGET_FILE:rostrum> ${case} ${Qt6Core_VERSION})
        set_tests_properties(session_bus_lost_${case} PROPERTIES TIMEOUT 60 SKIP_RETURN_CODE 77)
    endforeach()
endif()

find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND)
    add_test(NAME opendeck_plugin COMMAND ${Python3_EXECUTABLE} -B
        ${PROJECT_SOURCE_DIR}/tools/opendeck/test_plugin.py)
    set_tests_properties(opendeck_plugin PROPERTIES TIMEOUT 30)
    add_test(NAME offscreen_diagnostics COMMAND ${Python3_EXECUTABLE} -B
        ${CMAKE_CURRENT_SOURCE_DIR}/test_offscreen_diagnostics.py)
    set_tests_properties(offscreen_diagnostics PROPERTIES TIMEOUT 45)
    add_test(NAME appimage_audit COMMAND ${Python3_EXECUTABLE} -B
        ${CMAKE_CURRENT_SOURCE_DIR}/test_appimage_audit.py)
    add_test(NAME set_version COMMAND ${Python3_EXECUTABLE} -B
        ${CMAKE_CURRENT_SOURCE_DIR}/test_set_version.py)
    add_test(NAME release_latest COMMAND ${Python3_EXECUTABLE} -B
        ${CMAKE_CURRENT_SOURCE_DIR}/test_release_latest.py)
    rostrum_add_test(tst_releasefeed)
    target_compile_definitions(tst_releasefeed PRIVATE
        ROSTRUM_PYTHON="${Python3_EXECUTABLE}" ROSTRUM_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
endif()

# Desktop metadata checks run where the validators are installed (CI's app build has both).
find_program(APPSTREAMCLI_EXECUTABLE appstreamcli)
if(APPSTREAMCLI_EXECUTABLE)
    add_test(NAME metainfo_valid
        COMMAND ${APPSTREAMCLI_EXECUTABLE} validate --no-net ${PROJECT_SOURCE_DIR}/data/${ROSTRUM_APP_ID}.metainfo.xml)
endif()
find_program(DESKTOP_FILE_VALIDATE_EXECUTABLE desktop-file-validate)
if(DESKTOP_FILE_VALIDATE_EXECUTABLE)
    add_test(NAME desktop_file_valid
        COMMAND ${DESKTOP_FILE_VALIDATE_EXECUTABLE} ${PROJECT_SOURCE_DIR}/data/${ROSTRUM_APP_ID}.desktop)
endif()

# Explicit opt-in; a missing prerequisite is a configuration error, never a skip.
if(ROSTRUM_AUDIO_INTEGRATION_TESTS)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    foreach(tool pipewire wireplumber pw-cat pw-cli pw-dump pw-link dbus-daemon)
        find_program(AUDIO_${tool} NAMES ${tool} REQUIRED)
    endforeach()
    add_test(NAME audio_safety COMMAND ${Python3_EXECUTABLE}
        ${CMAKE_CURRENT_SOURCE_DIR}/integration/audio-safety.py
        --driver $<TARGET_FILE:rostrum-graphtest>)
    add_test(NAME audio_safety_fixture COMMAND ${Python3_EXECUTABLE}
        ${CMAKE_CURRENT_SOURCE_DIR}/integration/test_fixture.py
        $<TARGET_FILE:rostrum-graphtest> -v)
    add_test(NAME audio_safety_lifecycle COMMAND ${Python3_EXECUTABLE}
        ${CMAKE_CURRENT_SOURCE_DIR}/integration/test_lifecycle.py
        $<TARGET_FILE:rostrum-graphtest> -v)
    add_test(NAME audio_readiness COMMAND ${Python3_EXECUTABLE}
        ${CMAKE_CURRENT_SOURCE_DIR}/integration/readiness-routing.py $<TARGET_FILE:rostrum-graphtest>)
    # Exported rules read by native clients and by a private pipewire-pulse.
    foreach(tool pipewire-pulse pacat)
        find_program(AUDIO_${tool} NAMES ${tool} REQUIRED)
    endforeach()
    # A playback app that replaces its stream in one burst, so PipeWire can reuse the node ID.
    add_executable(rostrum-test-stream integration/stream-recreate.cpp)
    target_link_libraries(rostrum-test-stream PRIVATE PkgConfig::PipeWire m)
    add_test(NAME audio_rule_fragments COMMAND ${Python3_EXECUTABLE}
        ${CMAKE_CURRENT_SOURCE_DIR}/integration/rule-fragments.py $<TARGET_FILE:rostrum-graphtest>)
    add_test(NAME audio_stream_replacement COMMAND ${Python3_EXECUTABLE}
        ${CMAKE_CURRENT_SOURCE_DIR}/integration/stream-replacement.py $<TARGET_FILE:rostrum-graphtest>
        $<TARGET_FILE:rostrum-test-stream>)
    add_test(NAME audio_wireplumber_restart COMMAND ${Python3_EXECUTABLE}
        ${CMAKE_CURRENT_SOURCE_DIR}/integration/wireplumber-restart.py $<TARGET_FILE:rostrum-graphtest>
        $<TARGET_FILE:rostrum-test-stream>)
    # With the filter plugin built, Studio Voice is on during the restarts, as when #29 was seen.
    set(wireplumber_restart_idle_plugin "")
    if(TARGET rostrum-dsp)
        set(wireplumber_restart_idle_plugin $<TARGET_FILE:rostrum-dsp>)
    endif()
    add_test(NAME audio_wireplumber_restart_idle COMMAND ${Python3_EXECUTABLE}
        ${CMAKE_CURRENT_SOURCE_DIR}/integration/wireplumber-restart-idle.py $<TARGET_FILE:rostrum-graphtest>
        $<TARGET_FILE:rostrum-test-stream> ${wireplumber_restart_idle_plugin})
    add_test(NAME audio_pipewire_restart COMMAND ${Python3_EXECUTABLE}
        ${CMAKE_CURRENT_SOURCE_DIR}/integration/pipewire-restart.py $<TARGET_FILE:rostrum-graphtest>
        $<TARGET_FILE:rostrum-test-stream>)
    add_test(NAME audio_obs_capture_lost COMMAND ${Python3_EXECUTABLE}
        ${CMAKE_CURRENT_SOURCE_DIR}/integration/obs-capture-lost.py $<TARGET_FILE:rostrum-graphtest>)
    # Other mixers changing Rostrum's nodes or the mic device (#55).
    add_test(NAME audio_external_changes COMMAND ${Python3_EXECUTABLE}
        ${CMAKE_CURRENT_SOURCE_DIR}/integration/external-changes.py $<TARGET_FILE:rostrum-graphtest>)
    if(TARGET rostrum)
        # The real app's quit path; needs the app build.
        add_test(NAME audio_quit_signals COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/integration/quit-signals.py $<TARGET_FILE:rostrum>
            $<TARGET_FILE:rostrum-graphtest> $<TARGET_FILE:rostrum-test-stream>)
        set_tests_properties(audio_quit_signals PROPERTIES
            TIMEOUT 180 RUN_SERIAL TRUE LABELS "audio-integration")
    endif()
    if(TARGET rostrum-dsp)
        set(mic_filter_test_options "")
        if(ROSTRUM_DSP_DENOISE)
            list(APPEND mic_filter_test_options --denoise)
        endif()
        # The scheduling test reads the graph quantum and changes the private daemon's settings.
        foreach(tool pw-top pw-metadata)
            find_program(AUDIO_${tool} NAMES ${tool} REQUIRED)
        endforeach()
        add_test(NAME audio_mic_filter_scheduling COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/integration/mic-filter-scheduling.py
            $<TARGET_FILE:rostrum-graphtest> $<TARGET_FILE:rostrum-dsp> ${mic_filter_test_options})
        set_tests_properties(audio_mic_filter_scheduling PROPERTIES
            TIMEOUT 180 RUN_SERIAL TRUE LABELS "audio-integration")
        add_test(NAME audio_mic_filter_release COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/integration/mic-filter-release.py
            $<TARGET_FILE:rostrum-graphtest> $<TARGET_FILE:rostrum-dsp>)
        set_tests_properties(audio_mic_filter_release PROPERTIES
            TIMEOUT 180 RUN_SERIAL TRUE LABELS "audio-integration")
        add_test(NAME audio_mic_filter_filtered_stable COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/integration/mic-filter-filtered-stable.py
            $<TARGET_FILE:rostrum-graphtest> $<TARGET_FILE:rostrum-dsp>)
        set_tests_properties(audio_mic_filter_filtered_stable PROPERTIES
            TIMEOUT 180 RUN_SERIAL TRUE LABELS "audio-integration")
        add_test(NAME audio_mic_filter_breaker COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/integration/mic-filter-breaker.py
            $<TARGET_FILE:rostrum-graphtest> $<TARGET_FILE:rostrum-dsp>)
        set_tests_properties(audio_mic_filter_breaker PROPERTIES
            TIMEOUT 180 RUN_SERIAL TRUE LABELS "audio-integration")
        # Sounds in voice chat, with Studio Voice on and off. pw-mon reports every link the daemon
        # makes, so an app passing through the raw mic cannot hide between two graph polls.
        find_program(AUDIO_pw-mon NAMES pw-mon REQUIRED)
        add_test(NAME audio_chat_mic COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/integration/chat-mic.py
            $<TARGET_FILE:rostrum-graphtest> $<TARGET_FILE:rostrum-dsp>)
        set_tests_properties(audio_chat_mic PROPERTIES
            TIMEOUT 180 RUN_SERIAL TRUE LABELS "audio-integration")
        if(ROSTRUM_DSP_DENOISE)
            # Measures how long rostrum.micfx holds the private daemon's realtime thread.
            find_program(AUDIO_pw-profiler NAMES pw-profiler REQUIRED)
            add_test(NAME audio_mic_filter_denoise_worker COMMAND ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/integration/mic-filter-denoise-worker.py
                $<TARGET_FILE:rostrum-graphtest> $<TARGET_FILE:rostrum-dsp>)
            set_tests_properties(audio_mic_filter_denoise_worker PROPERTIES
                TIMEOUT 180 RUN_SERIAL TRUE LABELS "audio-integration")
        endif()
    endif()
    # Headphones and Stream sends: levels, solo, fallback, upgrade and realtime cost.
    find_program(AUDIO_pw-profiler NAMES pw-profiler REQUIRED)
    add_test(NAME audio_per_mix_levels COMMAND ${Python3_EXECUTABLE}
        ${CMAKE_CURRENT_SOURCE_DIR}/integration/per-mix-levels.py $<TARGET_FILE:rostrum-graphtest>)
    set_tests_properties(audio_per_mix_levels PROPERTIES
        TIMEOUT 180 RUN_SERIAL TRUE LABELS "audio-integration")
    # Lifecycle regressions deliberately interrupt private jobs; serialize audio tests.
    set_tests_properties(audio_safety audio_safety_fixture audio_safety_lifecycle audio_readiness
        audio_rule_fragments audio_stream_replacement audio_wireplumber_restart audio_wireplumber_restart_idle
        audio_pipewire_restart audio_obs_capture_lost audio_external_changes audio_per_mix_levels PROPERTIES
        TIMEOUT 180 RUN_SERIAL TRUE LABELS "audio-integration")
endif()
