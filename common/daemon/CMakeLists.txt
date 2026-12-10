# Root's rules for the session resolver's records (10.15) and the application matcher (10.19): pure, for the tests
# and the fuzz targets too; the origin of a new scope (12.11).
add_library(pnv-resrules STATIC resrules.c appmatch.c origin.c)
target_include_directories(pnv-resrules PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(pnv-resrules PUBLIC pnv-profile)

# libnftables: the resolver's elements, one netlink batch per record (10.15).
pkg_check_modules(LIBNFTABLES REQUIRED IMPORTED_TARGET libnftables)
add_library(pnv-daemon STATIC core.c data.c ip4plan.c liveness.c nft.c plugin.c pool.c probe.c probe6.c apps.c resolver.c routing.c direct.c rundir.c secrets.c server.c state.c status.c tun.c units.c version.c)
target_include_directories(pnv-daemon PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(pnv-daemon PRIVATE PNV_VERSION="${PNV_VERSION}" PUBLIC G_LOG_DOMAIN="plasma-nm-vpn")
target_link_libraries(pnv-daemon PUBLIC pnv-profile pnv-lists pnv-resrules PkgConfig::LIBNFTABLES PkgConfig::LIBNM PkgConfig::GLIB PkgConfig::JSONGLIB)
install(FILES ${PROJECT_SOURCE_DIR}/common/data/guard.nft ${PROJECT_SOURCE_DIR}/common/data/killswitch.nft
        DESTINATION share/plasma-nm-vpn)
# The version of plasma-nm-vpn-common, which each daemon checks against its own (data.c).
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/version "${PNV_VERSION}\n")
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/version DESTINATION ${PNV_SHARE})
