add_executable(test-version test_version.c)
target_link_libraries(test-version PRIVATE pnv-daemon)
add_test(NAME version COMMAND test-version)

add_executable(test-compat test_compat.c)
target_link_libraries(test-compat PRIVATE pnv-daemon)
add_test(NAME compat-exemption COMMAND test-compat ${PROJECT_SOURCE_DIR}/common/data)

add_executable(test-profile test_profile.c)
target_link_libraries(test-profile PRIVATE pnv-profile)
add_test(NAME profile COMMAND test-profile)

add_executable(test-server test_server.c)
target_link_libraries(test-server PRIVATE pnv-daemon)
add_test(NAME server COMMAND test-server)
add_executable(test-resolver-dns test_resolver_dns.c)
target_link_libraries(test-resolver-dns PRIVATE pnv-dns)
add_test(NAME resolver-dns COMMAND test-resolver-dns)

add_executable(test-resrules test_resrules.c)
target_link_libraries(test-resrules PRIVATE pnv-resrules)
add_test(NAME resrules COMMAND test-resrules)

add_executable(test-lists test_lists.c)
target_compile_definitions(test-lists PRIVATE PNV_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
target_link_libraries(test-lists PRIVATE pnv-lists)
add_test(NAME lists COMMAND test-lists)

add_executable(test-sb-config test_sb_config.c)
target_link_libraries(test-sb-config PRIVATE pnv-sb-config)
add_test(NAME sb-config COMMAND test-sb-config ${PROJECT_SOURCE_DIR}/backends/sb/data
         ${PROJECT_SOURCE_DIR}/tests/golden/sing-box-1.14.8)

add_executable(test-awg-profile test_awg_profile.c)
target_link_libraries(test-awg-profile PRIVATE pnv-profile)
add_test(NAME awg-profile COMMAND test-awg-profile ${PROJECT_SOURCE_DIR}/backends/awg/data/amneziawg-params.list)

add_executable(test-awg-config test_awg_config.c)
target_link_libraries(test-awg-config PRIVATE pnv-awg-config)
add_test(NAME awg-config COMMAND test-awg-config ${PROJECT_SOURCE_DIR}/backends/awg/data/amneziawg-params.list
         ${PROJECT_SOURCE_DIR}/tests/golden/amneziawg-tools-v3.1.20260812)

add_executable(test-ip4plan test_ip4plan.c)
target_link_libraries(test-ip4plan PRIVATE pnv-daemon)
add_test(NAME ip4plan COMMAND test-ip4plan)

add_executable(test-pool6 test_pool6.c)
target_link_libraries(test-pool6 PRIVATE pnv-daemon)
add_test(NAME pool6 COMMAND test-pool6)

add_executable(test-xray-config test_xray_config.c)
target_link_libraries(test-xray-config PRIVATE pnv-xray-config)
add_test(NAME xray-config COMMAND test-xray-config ${PROJECT_SOURCE_DIR}/backends/xray/data
         ${PROJECT_SOURCE_DIR}/tests/golden/xray-26.11.9)

add_executable(test-subscription test_subscription.c)
target_link_libraries(test-subscription PRIVATE pnv-profile)
add_test(NAME subscription COMMAND test-subscription ${PROJECT_SOURCE_DIR})

add_executable(test-import test_import.c)
target_link_libraries(test-import PRIVATE pnv-profile)
add_test(NAME import COMMAND test-import ${PROJECT_SOURCE_DIR})

add_executable(test-export test_export.c)
target_link_libraries(test-export PRIVATE pnv-profile)
add_test(NAME export COMMAND test-export ${PROJECT_SOURCE_DIR})

add_executable(test-liveness test_liveness.c)
target_link_libraries(test-liveness PRIVATE pnv-daemon)
add_test(NAME liveness COMMAND test-liveness)

if(BUILD_EDITORS)
    add_executable(test-blocks widgets/test_blocks.cpp)
    target_link_libraries(test-blocks PRIVATE pnv-widgets Qt6::Test)
    add_test(NAME blocks COMMAND test-blocks)
    set_tests_properties(blocks PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)
    add_executable(test-import-widget widgets/test_import_widget.cpp)
    target_compile_definitions(test-import-widget PRIVATE PNV_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
    target_link_libraries(test-import-widget PRIVATE pnv-widgets Qt6::Test)
    add_test(NAME import-widget COMMAND test-import-widget)
    set_tests_properties(import-widget PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)
    add_executable(test-export-dialog widgets/test_export_dialog.cpp)
    target_link_libraries(test-export-dialog PRIVATE pnv-widgets Qt6::Test)
    add_test(NAME export-dialog COMMAND test-export-dialog)
    set_tests_properties(export-dialog PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)
    add_executable(test-updater updater/test_updater.cpp)
    target_compile_definitions(test-updater PRIVATE PNV_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
    target_link_libraries(test-updater PRIVATE pnv-updater-core Qt6::Test)
    add_test(NAME updater COMMAND test-updater)
    add_executable(test-merge updater/test_merge.cpp)
    target_link_libraries(test-merge PRIVATE pnv-updater-core Qt6::Test)
    add_test(NAME merge COMMAND test-merge)
    add_executable(test-routing-block widgets/test_routing_block.cpp)
    target_link_libraries(test-routing-block PRIVATE pnv-widgets Qt6::Test)
    add_test(NAME routing-block COMMAND test-routing-block)
    set_tests_properties(routing-block PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)
    add_executable(test-banner widgets/test_banner.cpp)
    target_link_libraries(test-banner PRIVATE pnv-widgets Qt6::Test)
    add_test(NAME banner COMMAND test-banner)
    set_tests_properties(banner PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)

    set(meta_ru_name "Тестовое \"имя\"")
    set(meta_ru_description "Тестовое описание \\ с обратной чертой")
    pnv_editor_metadata(${CMAKE_CURRENT_BINARY_DIR}/test-editor.json
        SERVICE org.freedesktop.NetworkManager.pnv.hysteria2
        NAME "Test" DESCRIPTION "Test editor" NAME_RU "${meta_ru_name}" DESCRIPTION_RU "${meta_ru_description}")
    add_test(NAME editor-metadata COMMAND ${CMAKE_COMMAND} -DFILE=${CMAKE_CURRENT_BINARY_DIR}/test-editor.json
             -DSERVICE=org.freedesktop.NetworkManager.pnv.hysteria2 "-DNAME_RU=${meta_ru_name}"
             "-DDESCRIPTION_RU=${meta_ru_description}" -P ${CMAKE_CURRENT_SOURCE_DIR}/widgets/check-metadata.cmake)
endif()

if(BUILD_EDITORS)
    add_executable(test-hysteria2-editor editors/test_hysteria2_editor.cpp)
    target_compile_definitions(test-hysteria2-editor PRIVATE PNV_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
    target_link_libraries(test-hysteria2-editor PRIVATE pnv-hysteria2-editor Qt6::Test)
    add_test(NAME hysteria2-editor COMMAND test-hysteria2-editor)
    set_tests_properties(hysteria2-editor PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)
    add_executable(test-sb-editors editors/test_sb_editors.cpp)
    target_compile_definitions(test-sb-editors PRIVATE PNV_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
    target_link_libraries(test-sb-editors PRIVATE pnv-tuic-editor pnv-anytls-editor pnv-shadowtls-editor pnv-vmess-editor
                          Qt6::Test)
    add_test(NAME sb-editors COMMAND test-sb-editors)
    set_tests_properties(sb-editors PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)
    add_executable(test-vless-editor editors/test_vless_editor.cpp)
    target_compile_definitions(test-vless-editor PRIVATE PNV_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
    target_link_libraries(test-vless-editor PRIVATE pnv-vless-editor Qt6::Test)
    add_test(NAME vless-editor COMMAND test-vless-editor)
    set_tests_properties(vless-editor PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)
    add_executable(test-awg-editor editors/test_awg_editor.cpp)
    target_compile_definitions(test-awg-editor PRIVATE PNV_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
    target_link_libraries(test-awg-editor PRIVATE pnv-awg-editor Qt6::Test)
    add_test(NAME awg-editor COMMAND test-awg-editor)
    set_tests_properties(awg-editor PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)

    # The plugins as plasma-nm loads them, in Russian (8.21): the catalog compiled here from po/ru, and the
    # ru_RU.UTF-8 locale built here too (gettext ignores LANGUAGE in the C locale), so no system setup is needed.
    find_program(PNV_MSGFMT msgfmt REQUIRED)
    find_program(PNV_LOCALEDEF localedef REQUIRED)
    find_file(PNV_RU_LOCALE ru_RU PATHS /usr/share/i18n/locales NO_DEFAULT_PATH REQUIRED)
    set(locale ${CMAKE_CURRENT_BINARY_DIR}/locale)
    set(locpath ${CMAKE_CURRENT_BINARY_DIR}/locpath)
    add_custom_command(OUTPUT ${locale}/ru/LC_MESSAGES/plasma-nm-vpn.mo
        COMMAND ${CMAKE_COMMAND} -E make_directory ${locale}/ru/LC_MESSAGES
        COMMAND ${PNV_MSGFMT} -o ${locale}/ru/LC_MESSAGES/plasma-nm-vpn.mo ${PROJECT_SOURCE_DIR}/po/ru/plasma-nm-vpn.po
        DEPENDS ${PROJECT_SOURCE_DIR}/po/ru/plasma-nm-vpn.po)
    add_custom_command(OUTPUT ${locpath}/ru_RU.UTF-8/LC_MESSAGES/SYS_LC_MESSAGES
        COMMAND ${CMAKE_COMMAND} -E make_directory ${locpath}
        COMMAND ${PNV_LOCALEDEF} -i ru_RU -f UTF-8 ${locpath}/ru_RU.UTF-8)
    add_custom_target(test-catalog-ru DEPENDS ${locale}/ru/LC_MESSAGES/plasma-nm-vpn.mo
                                              ${locpath}/ru_RU.UTF-8/LC_MESSAGES/SYS_LC_MESSAGES)
    set(modules plasmanetworkmanagement_pnv_hysteria2ui plasmanetworkmanagement_pnv_tuicui
        plasmanetworkmanagement_pnv_anytlsui plasmanetworkmanagement_pnv_shadowtlsui plasmanetworkmanagement_pnv_vlessui
        plasmanetworkmanagement_pnv_amneziawgui plasmanetworkmanagement_pnv_trojanui plasmanetworkmanagement_pnv_shadowsocksui
        plasmanetworkmanagement_pnv_vmessui)
    add_executable(test-editor-plugins editors/test_editor_plugins.cpp)
    add_dependencies(test-editor-plugins test-catalog-ru ${modules})
    target_compile_definitions(test-editor-plugins PRIVATE PNV_LOCALE_DIR="${locale}" PNV_LOCPATH="${locpath}")
    target_link_libraries(test-editor-plugins PRIVATE pnv-editor-common pnv-updater-core Qt6::Test)
    set(module_files)
    foreach(m ${modules})
        list(APPEND module_files $<TARGET_FILE:${m}>)
    endforeach()
    add_test(NAME editor-plugins COMMAND test-editor-plugins ${module_files})
    set_tests_properties(editor-plugins PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)
endif()
