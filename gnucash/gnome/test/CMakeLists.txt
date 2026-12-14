set(MODULEPATH ${CMAKE_SOURCE_DIR}/gnucash/gnome/)

set(GNOME_TEST_INCLUDE_DIRS
  ${CMAKE_BINARY_DIR}/common # for config.h
  ${CMAKE_SOURCE_DIR}/common/test-core
  ${CMAKE_SOURCE_DIR}/gnucash/gnome/
  ${CMAKE_SOURCE_DIR}/gnucash/gnome-utils/
  ${CMAKE_SOURCE_DIR}/libgnucash/engine
  ${GUILE_INCLUDE_DIRS}
)

set(GNOME_TEST_LIBS
        gnc-gnome
        gnc-test-engine
        test-core
        ${GUILE_LDFLAGS})

macro(add_gnome_test _TARGET _SOURCE_FILES)
  gnc_add_test(${_TARGET} "${_SOURCE_FILES}" GNOME_TEST_INCLUDE_DIRS GNOME_TEST_LIBS)
endmacro()

gnc_add_test_with_guile(test-invoice-report-builtin-default test-invoice-report-builtin-default.cpp
  GNOME_TEST_INCLUDE_DIRS GNOME_TEST_LIBS
)

set(GUILE_DEPENDS
  scm-core-utils
  test-core
  gnc-test-engine
  gnc-app-utils
  gnc-core-utils
  gnc-engine
)

set (test_assistant-stock-transaction_SOURCES
  gtest-assistant-stock-transaction.cpp
)

set (test_assistant-stock-transaction_INCLUDE_DIRS
  ${CMAKE_BINARY_DIR}/common
  ${CMAKE_SOURCE_DIR}/libgnucash/engine
  ${GNOME_UTILS_GUI_TEST_INCLUDE_DIRS}
  ${CMAKE_SOURCE_DIR}/gnucash/register/ledger-core
  ${CMAKE_SOURCE_DIR}/gnucash/register/register-core
  ${CMAKE_SOURCE_DIR}/gnucash/register/register-gnome
  ${GNOME_UTILS_GUI_TEST_LIBS}
  ${GLIB2_INCLUDE_DIRS}
)

set (test_assistant-stock-transaction_LIBS
  gnc-engine
  gnc-gnome
  gnc-gnome-utils
  gtest
)

gnc_add_test (test-assistant-stock-transaction
  "${test_assistant-stock-transaction_SOURCES}"
  test_assistant-stock-transaction_INCLUDE_DIRS
  test_assistant-stock-transaction_LIBS
)

if(UNIX AND NOT APPLE)
  # Package builders can run the GUI tests against the installed package.
  # Its libraries and Guile modules must come from the same installation.
  if(GNC_TEST_INSTALLED_GUI)
    set(gui_test_program "${GNC_TEST_INSTALLED_GUI}")
    set(gui_test_env "")
  else()
    get_guile_env()
    set(gui_test_program "$<TARGET_FILE:gnucash>")
    set(gui_test_env "${GUILE_ENV}")
  endif()
  add_test(NAME test-close-report-tab COMMAND ${Python3_EXECUTABLE}
    ${CMAKE_CURRENT_SOURCE_DIR}/test-close-tab.py ${gui_test_program}
    ${CMAKE_SOURCE_DIR}/doc/examples/reg_doc_example.gnucash
    ${CMAKE_CURRENT_SOURCE_DIR}/test-close-report-tab.scm "Closed queued and rendering report tabs")
  add_test(NAME test-close-register-tab COMMAND ${Python3_EXECUTABLE}
    ${CMAKE_CURRENT_SOURCE_DIR}/test-close-tab.py ${gui_test_program}
    ${CMAKE_SOURCE_DIR}/doc/examples/reg_doc_example.gnucash
    ${CMAKE_CURRENT_SOURCE_DIR}/test-close-register-tab.scm "Closed register with accessible retained")
  set_tests_properties(test-close-report-tab test-close-register-tab PROPERTIES ENVIRONMENT "${gui_test_env}"
    SKIP_RETURN_CODE 77 TIMEOUT 75)
  add_dependencies(testbuild gnucash)
  if(WITH_PYTHON)
    add_test(NAME test-python-startup COMMAND ${Python3_EXECUTABLE}
      ${CMAKE_CURRENT_SOURCE_DIR}/test-python-startup.py ${gui_test_program}
      ${CMAKE_SOURCE_DIR}/doc/examples/reg_doc_example.gnucash)
    set_tests_properties(test-python-startup PROPERTIES ENVIRONMENT "${gui_test_env}"
      SKIP_RETURN_CODE 77 TIMEOUT 200)
    add_dependencies(testbuild gncmod-python)
  endif()
endif()

set_dist_list(test_gnome_DIST
  CMakeLists.txt
  test-close-tab.py
  test-python-startup.py
  test-close-report-tab.scm
  test-close-register-tab.scm
  test-invoice-report-builtin-default.cpp
  ${test_gnome_scheme_SOURCES}
  ${test_gnome_SOURCES}
  ${test_assistant-stock-transaction_SOURCES}
)
