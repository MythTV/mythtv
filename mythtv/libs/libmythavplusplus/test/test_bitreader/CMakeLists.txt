# SPDX-License-Identifier: Unlicense
# Created by Scott Theisen, 2026

add_executable(test_bitreader test_bitreader.cpp test_bitreader.h)

target_include_directories(test_bitreader PRIVATE ../../..)

target_link_libraries(test_bitreader PUBLIC Qt${QT_VERSION_MAJOR}::Test)

add_test(NAME BitReader COMMAND test_bitreader)
