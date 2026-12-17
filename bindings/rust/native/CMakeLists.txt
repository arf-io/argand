cmake_minimum_required(VERSION 3.20)
project(ArgandRustSDK LANGUAGES C)

find_package(Argand 0.2 CONFIG REQUIRED COMPONENTS argand ${ARGAND_RUST_COMPONENTS}
             PATHS "${ARGAND_SDK_PREFIX}" NO_DEFAULT_PATH)

get_target_property(include_dirs Argand::argand INTERFACE_INCLUDE_DIRECTORIES)
string(REPLACE ";" "\n" include_dirs "${include_dirs}")
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>/include-dirs"
     CONTENT "${include_dirs}\n")

# The app kit (feature `kit`): its own package, ArgandKit, installed into the
# same prefix from apps/kit. It is a static library that links the SDK
# components it names and, when it was built with its window harness, GTK 4.
set(kit_components "")
set(kit_include_dirs "")
set(kit_libraries "")
set(kit_gtk 0)
set(kit_config "")
if(ARGAND_RUST_KIT)
    find_package(ArgandKit CONFIG REQUIRED PATHS "${ARGAND_SDK_PREFIX}" NO_DEFAULT_PATH)
    # The file the package was read from: build.rs runs again when it changes, as when the kit is
    # installed again with or without its window harness.
    set(kit_config "${ArgandKit_CONFIG}")
    get_target_property(kit_include_dirs ArgandKit::kit INTERFACE_INCLUDE_DIRECTORIES)
    if(ArgandKit_HAVE_GTK)
        set(kit_gtk 1)
    endif()
    get_target_property(kit_links ArgandKit::kit INTERFACE_LINK_LIBRARIES)
    foreach(link IN LISTS kit_links)
        # A dependency for the link alone is the dependency.
        if(link MATCHES "^\\$<LINK_ONLY:(.+)>$")
            set(link "${CMAKE_MATCH_1}")
        endif()
        if(link MATCHES "^Argand::(.+)$")
            list(APPEND kit_components "${CMAKE_MATCH_1}")
        elseif(TARGET "${link}")
            # A target the kit found for itself (GTK 4, through pkg-config):
            # the libraries it names, each in full, and the folders it links from, which a GTK
            # outside the default prefix may name. Its link options are not carried: a library
            # named by its full path, as pkg-config's IMPORTED_TARGET names it, needs none.
            get_target_property(libraries "${link}" INTERFACE_LINK_LIBRARIES)
            foreach(library IN LISTS libraries)
                if(library MATCHES "^\\$<LINK_ONLY:(.+)>$")
                    set(library "${CMAKE_MATCH_1}")
                endif()
                if(library)
                    list(APPEND kit_libraries "${library}")
                endif()
            endforeach()
            get_target_property(folders "${link}" INTERFACE_LINK_DIRECTORIES)
            foreach(folder IN LISTS folders)
                if(folder)
                    list(APPEND kit_libraries "-L${folder}")
                endif()
            endforeach()
        else()
            list(APPEND kit_libraries "${link}")
        endif()
    endforeach()
endif()
string(REPLACE ";" "\n" kit_include_dirs "${kit_include_dirs}")
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>/kit-include-dirs"
     CONTENT "${kit_include_dirs}\n")
list(REMOVE_DUPLICATES kit_libraries)
string(REPLACE ";" "\n" kit_libraries "${kit_libraries}")
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>/kit-libraries" CONTENT "${kit_libraries}\n")
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>/kit-gtk" CONTENT "${kit_gtk}\n")
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>/kit-config" CONTENT "${kit_config}\n")

# Dependents precede their dependencies in the static link order.
set(archives "")
if(ARGAND_RUST_KIT)
    string(APPEND archives "kit\t$<TARGET_FILE:ArgandKit::kit>\n")
endif()
foreach(component IN ITEMS web_host posix_host gpu graph simulation spatial argand)
    if(component STREQUAL "argand" OR component IN_LIST ARGAND_RUST_COMPONENTS
       OR component IN_LIST kit_components)
        string(APPEND archives "${component}\t$<TARGET_FILE:Argand::${component}>\n")
    endif()
endforeach()
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>/archives" CONTENT "${archives}")

# What the archives were built with that a link must repeat: the sanitizer
# runtime of an instrumented SDK, for one. The package sets
# Argand_C_COMPILER_ID; this file is the crate's own copy of it (empty when
# the install predates the variable), read by build.rs.
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>/compiler-id" CONTENT "${Argand_C_COMPILER_ID}\n")
get_target_property(link_options Argand::argand INTERFACE_LINK_OPTIONS)
if(NOT link_options)
    set(link_options "")
endif()
string(REPLACE ";" "\n" link_options "${link_options}")
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>/link-options" CONTENT "${link_options}\n")
